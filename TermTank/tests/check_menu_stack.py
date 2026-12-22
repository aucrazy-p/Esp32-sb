import argparse
from collections import defaultdict
from dataclasses import dataclass, field
from functools import cache
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from board_registry import firmware_boards


MINIMUM_SPARE_BYTES = 1024
FUNCTION_SYMBOL = re.compile(r"^([\da-f]+)\s+.*?\bF\s+\S+\s+([\da-f]+)\s+")
SYMBOL = re.compile(r"^([\da-f]+) <(.+)>:$")
INSTRUCTION = re.compile(r"^([\da-f]+):\s+[\da-f]+\s+([\w.]+)\s*(.*)$")
STACK_ENTRY = re.compile(r"^a1, (0x[\da-f]+|\d+)$")
DIRECT_TARGET = re.compile(r"^([\da-f]+) <")
LITERAL_TARGET = re.compile(r"^(a\d+), .*\(([\da-f]+) <")
CALLS = {"call0", "call4", "call8", "call12", "j"}
REGISTER_CALLS = {"callx0", "callx4", "callx8", "callx12", "jx"}


@dataclass
class Function:
    name: str
    first_instruction: tuple[str, str] | None = None
    dynamic_stack: bool = False
    calls: set[int] = field(default_factory=set)
    registers_called: set[str] = field(default_factory=set)
    register_targets: dict[str, set[int]] = field(default_factory=dict)

    def add_instruction(self, operation, operands):
        if self.first_instruction is None:
            self.first_instruction = operation, operands
        if operation == "movsp" and operands.partition(",")[0].strip() in ("a1", "sp"):
            self.dynamic_stack = True
        if operation in CALLS and (target := DIRECT_TARGET.match(operands)):
            self.calls.add(int(target[1], 16))
        if operation in REGISTER_CALLS:
            self.registers_called.add(operands)
        if operation == "l32r" and (target := LITERAL_TARGET.match(operands)):
            self.register_targets.setdefault(target[1], set()).add(int(target[2], 16))

    def short_name(self):
        return self.name.replace("(anonymous namespace)::", "").split("(", 1)[0]

    def targets(self):
        return self.calls.union(*(self.register_targets.get(reg, ()) for reg in self.registers_called))

    def stack_bytes(self):
        operation, operands = self.first_instruction or ("", "")
        entry = STACK_ENTRY.fullmatch(operands) if operation == "entry" else None
        if not entry or self.dynamic_stack:
            raise ValueError(f"Cannot determine fixed stack usage for {self.name}")
        return int(entry[1], 0)


def setting(path, key):
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith(f"{key}="):
            return line.split("=", 1)[1]
    raise ValueError(f"{key} is missing from {path}")


def read_functions(objdump, objcopy, elf):
    if not elf.is_file():
        raise FileNotFoundError(f"ELF is missing: {elf}")
    with TemporaryDirectory() as directory:
        instruction_elf = Path(directory) / elf.name
        copy = subprocess.run(
            [str(objcopy), "--remove-section", ".xt.prop", "--remove-section", ".xt.insn",
             str(elf), str(instruction_elf)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        if copy.returncode:
            raise ValueError(f"Xtensa objcopy could not prepare {elf}: {copy.stderr.strip()}")
        return disassemble(objdump, instruction_elf)


def padded_jump(match, extent):
    # An Xtensa j occupies three bytes. A jump to PC + 4 skips a single
    # padding byte that objdump -D can decode as part of the next instruction.
    if match[2] == "j" and (target := DIRECT_TARGET.match(match[3])):
        address = int(target[1], 16)
        if address == int(match[1], 16) + 4 and address in extent:
            return address
    return None


def read_aligned_tail(objdump, elf, function, start, stop):
    while start < stop:
        result = subprocess.run(
            [str(objdump), "-D", "-C", "-j", ".flash.text", "-j", ".iram0.text",
             f"--start-address={start:#x}", f"--stop-address={stop:#x}", str(elf)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        instructions = [m for line in result.stdout.splitlines() if (m := INSTRUCTION.match(line))]
        if result.returncode or not instructions or int(instructions[0][1], 16) != start:
            raise ValueError(f"Cannot disassemble {function.name} at {start:#x}")
        for match in instructions:
            function.add_instruction(match[2], match[3].strip())
            if (target := padded_jump(match, range(start, stop))) is not None:
                start = target
                break
        else:
            return


def disassemble(objdump, elf):
    command = [str(objdump), "-t", "-D", "-C", "-j", ".flash.text", "-j", ".iram0.text", str(elf)]
    extents = {}
    functions = {}
    current = None
    current_extent = range(0)
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace") as tool:
        for line in tool.stdout:
            if match := FUNCTION_SYMBOL.match(line):
                address, size = (int(value, 16) for value in match.groups())
                if size:
                    extents[address] = range(address, address + size)
            elif match := SYMBOL.fullmatch(line.rstrip()):
                address = int(match[1], 16)
                if address in extents:
                    current_extent = extents[address]
                    current = functions[address] = Function(match[2])
            elif current and (match := INSTRUCTION.match(line)) and int(match[1], 16) in current_extent:
                current.add_instruction(match[2], match[3].strip())
                if (target := padded_jump(match, current_extent)) is not None:
                    read_aligned_tail(objdump, elf, current, target, current_extent.stop)
                    current = None
        if tool.wait():
            raise ValueError(f"Xtensa objdump could not disassemble {elf}")
    return functions


def require_function(functions, prefix, *, exact=False):
    matches = [
        address for address, function in functions.items()
        if function.name == prefix or (not exact and function.name.startswith(prefix))
    ]
    if len(matches) != 1:
        raise ValueError(f"Expected one ELF function for {prefix!r}, found {len(matches)}")
    return matches[0]


def menu_stack(functions):
    root = [
        require_function(functions, "main_task", exact=True),
        require_function(functions, "app_main", exact=True),
        require_function(functions, "tt::(anonymous namespace)::run()", exact=True),
    ]
    draw = require_function(functions, "tt::TouchMenu::draw(")
    for caller, callee in zip(root, root[1:]):
        if callee not in functions[caller].targets():
            raise ValueError(f"Missing call edge from {functions[caller].name} to {functions[callee].name}")

    callers = defaultdict(set)
    for address, function in functions.items():
        if function.name.startswith("tt::"):
            for target in function.targets() - {address}:
                callers[target].add(address)
    pending = [draw]
    reaches_draw = {draw}
    while pending:
        predecessors = callers[pending.pop()] - reaches_draw
        reaches_draw.update(predecessors)
        pending.extend(predecessors)
    if root[-1] not in reaches_draw:
        raise ValueError("Menu call graph has no project path from tt::run() to tt::TouchMenu::draw()")

    active = set()
    visited_draw = set()

    @cache
    def deepest(address, approaching_draw):
        if address in active:
            raise ValueError(f"Recursive or unresolved stack path at {functions[address].name}")
        active.add(address)
        approaching_draw = approaching_draw and address != draw
        if not approaching_draw:
            visited_draw.add(address)
        function = functions[address]
        candidates = [
            deepest(target, approaching_draw) for target in sorted(function.targets())
            if target != address and target in functions and functions[target].name.startswith("tt::")
            and (not approaching_draw or target in reaches_draw)
        ]
        active.remove(address)
        below, tail = max(candidates, default=(0, []), key=lambda candidate: candidate[0])
        return function.stack_bytes() + below, [address, *tail]

    size, tail = deepest(root[-1], True)
    for anchor in ("tt::draw_creature(", "tt::Canvas::polyline("):
        if require_function(functions, anchor) not in visited_draw:
            raise ValueError(f"Menu call graph does not reach {anchor}")
    return size + sum(functions[addr].stack_bytes() for addr in root[:-1]), [
        functions[addr] for addr in root[:-1] + tail
    ]


def main():
    parser = argparse.ArgumentParser(description="Check stack space for project-owned ESP32-S3 touch-menu drawing.")
    try:
        boards = firmware_boards()
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    parser.add_argument("--board", choices=boards, action="append", help="Check a board. Repeat to select multiple.")
    parser.add_argument("--build-root", type=Path, default=ROOT / "build", help="Parent of the board build directories.")
    parser.add_argument("--elf", type=Path, help="Use a different ELF with the selected board's sdkconfig.")
    parser.add_argument("--objdump", help="Xtensa objdump. Defaults to the executable in CMakeCache.txt.")
    parser.add_argument("--objcopy", help="Xtensa objcopy. Defaults to the executable in CMakeCache.txt.")
    args = parser.parse_args()
    if args.elf and (not args.board or len(args.board) != 1):
        parser.error("--elf requires exactly one --board")
    passed = True
    for board in dict.fromkeys(args.board or boards):
        try:
            folder = args.build_root / board
            limit = int(setting(folder / "sdkconfig", "CONFIG_ESP_MAIN_TASK_STACK_SIZE"))
            cmake_cache = folder / "CMakeCache.txt"
            objdump = args.objdump or setting(cmake_cache, "CMAKE_OBJDUMP:FILEPATH")
            objcopy = args.objcopy or setting(cmake_cache, "CMAKE_OBJCOPY:FILEPATH")
            functions = read_functions(objdump, objcopy, args.elf or folder / "termtank.elf")
            used, chain = menu_stack(functions)
            spare = limit - used
            ok = spare >= MINIMUM_SPARE_BYTES
            print(f"{board}: {'PASS' if ok else 'FAIL'} | stack {used} B | configured {limit} B | "
                  f"spare {spare} B (minimum {MINIMUM_SPARE_BYTES} B)")
            print("  " + " -> ".join(f"{item.short_name()} ({item.stack_bytes()})" for item in chain))
            passed &= ok
        except (ValueError, OSError) as exc:
            print(f"{board}: FAIL | {exc}")
            passed = False
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
