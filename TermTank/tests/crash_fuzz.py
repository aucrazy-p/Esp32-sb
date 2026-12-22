import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
import run

TESTS_DIR = Path(__file__).resolve().parent
DRIVER_SOURCE = TESTS_DIR / "crash_fuzz.cpp"
EXE_SUFFIX = ".exe" if sys.platform == "win32" else ""

WINDOWS_EXIT_CODES = {
    0xC0000005: "access violation",
    0xC000001D: "illegal instruction (UBSan trap)",
    0xC00000FD: "stack overflow",
    0xC0000409: "stack buffer overrun / fast fail",
    0xC0000374: "heap corruption",
    0xC0000094: "integer divide by zero",
    0x80000003: "breakpoint",
    3: "abort()",
}


def driver_path(asan):
    return run.SIM_DIR / "build" / f"crash_fuzz{'_asan' if asan else ''}{EXE_SUFFIX}"


def needs_build(path):
    if not path.exists():
        return True
    built = path.stat().st_mtime
    return any(p.exists() and p.stat().st_mtime > built for p in (*run.build_inputs(), DRIVER_SOURCE))


def build(path, asan):
    path.parent.mkdir(parents=True, exist_ok=True)
    compiler = run.find_compiler()
    sanitizers = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if asan else [
        "-fsanitize=undefined", "-fsanitize-trap=all", "-fno-sanitize=vptr",
    ]
    cmd = [
        compiler, "-std=gnu++20", "-O1", "-g", "-fno-omit-frame-pointer",
        run.SIM_VERSION_DEFINE,
        "-D_GLIBCXX_ASSERTIONS", "-fstack-protector-strong",
        *sanitizers,
        f"-I{run.SIM_DIR / 'stubs'}", f"-I{run.ROOT / 'src'}", f"-I{run.ROOT / 'include'}",
        *run.board_include_flags(),
        str(DRIVER_SOURCE), *[str(src) for src in run.CPP_SOURCES],
        "-o", str(path),
    ]
    if sys.platform == "win32":
        cmd[1:1] = ["-D_POSIX_THREAD_SAFE_FUNCTIONS", "-static"]
    print(f"Building {path.name} with {compiler}...", flush=True)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run(cmd, check=True, env=env)


def describe(code):
    if code is None:
        return "timeout (possible hang)"
    unsigned = code & 0xFFFFFFFF
    return WINDOWS_EXIT_CODES.get(unsigned, f"exit code {code} (0x{unsigned:08X})")


LOW_PRIORITY = {"creationflags": subprocess.IDLE_PRIORITY_CLASS} if sys.platform == "win32" else {
    "preexec_fn": lambda: os.nice(19)}


def run_seed(path, seed, args):
    cmd = [str(path), "--seed", str(seed), "--actions", str(args.actions)]
    if args.board is not None:
        cmd += ["--board", str(args.board)]
    start = time.monotonic()
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=args.timeout,
                                **LOW_PRIORITY)
    except subprocess.TimeoutExpired:
        return seed, None, "", time.monotonic() - start, cmd
    return seed, result.returncode, result.stderr, time.monotonic() - start, cmd


def trace_tail(cmd, timeout, lines=25):
    try:
        result = subprocess.run([*cmd, "--trace"], capture_output=True, text=True, errors="replace", timeout=timeout,
                                **LOW_PRIORITY)
        output = result.stdout
    except subprocess.TimeoutExpired as expired:
        output = expired.stdout.decode(errors="replace") if isinstance(expired.stdout, bytes) else (expired.stdout or "")
    return output.strip().splitlines()[-lines:]


def main():
    parser = argparse.ArgumentParser(description="Random-path crash fuzzing of the TermTank host simulator")
    parser.add_argument("--seeds", type=int, default=64, help="number of seeds to run")
    parser.add_argument("--start", type=int, default=1, help="first seed")
    parser.add_argument("--actions", type=int, default=3000, help="random actions per seed")
    parser.add_argument("--board", metavar="BOARD", help="pin every seed to a registered board slug, label, or index")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 4),
                        help="parallel seeds, default a quarter of the CPU cores; seeds run at idle priority")
    parser.add_argument("--timeout", type=float, default=300, help="seconds per seed before it counts as a hang")
    parser.add_argument("--asan", action="store_true", help="AddressSanitizer build; needs a compiler with ASan runtime")
    parser.add_argument("--duration", type=float, help="keep running new seeds for this many minutes")
    args = parser.parse_args()

    path = driver_path(args.asan)
    if needs_build(path):
        build(path, args.asan)
    if args.board is not None:
        catalog = subprocess.check_output([str(path), "--list-boards"], encoding="utf-8").splitlines()
        for index, line in enumerate(catalog):
            if args.board == str(index) or args.board in line.split("\t"):
                args.board = index
                break
        else:
            labels = ", ".join(line.split("\t")[0] for line in catalog)
            parser.error(f"unknown board {args.board!r}; available slugs: {labels}")

    failures = []
    ran = 0
    started = time.monotonic()
    next_seed = args.start
    deadline = started + args.duration * 60 if args.duration else None
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        while True:
            count = args.seeds if deadline is None else args.jobs * 4
            seeds = range(next_seed, next_seed + count)
            next_seed += count
            for seed, code, stderr, elapsed, cmd in pool.map(lambda s: run_seed(path, s, args), seeds):
                ran += 1
                if code == 0:
                    continue
                failures.append(seed)
                print(f"\nCRASH seed={seed}: {describe(code)} after {elapsed:.1f}s", flush=True)
                if stderr.strip():
                    print("  " + "\n  ".join(stderr.strip().splitlines()[-15:]))
                print("  last actions:")
                print("    " + "\n    ".join(trace_tail(cmd, args.timeout)))
                print(f"  reproduce: {' '.join(cmd)} --trace", flush=True)
            if deadline is None or time.monotonic() >= deadline:
                break
            print(f"{ran} seeds, {len(failures)} crashes, {(time.monotonic() - started) / 60:.1f} min", flush=True)

    total = time.monotonic() - started
    print(f"\n{ran} seeds x {args.actions} actions in {total:.1f}s: "
          f"{'no crashes' if not failures else f'{len(failures)} crashing seeds {failures}'}")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
