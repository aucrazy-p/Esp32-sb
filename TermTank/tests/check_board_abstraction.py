from pathlib import Path
import re
import sys


SRC = Path(__file__).resolve().parents[1] / "src"
BOARD_REFERENCE = re.compile(r"\b(?:TT_TARGET_[A-Z0-9_]+|BOARD_[A-Z0-9_]+)\b")


def main():
    findings = []
    for path in sorted(SRC.rglob("*")):
        relative = path.relative_to(SRC)
        if relative.parts[0] == "bsp" or path.suffix not in (".cpp", ".h"):
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            matches = BOARD_REFERENCE.findall(line)
            if matches:
                findings.append(f"src/{relative.as_posix()}:{number}: {', '.join(matches)}")
    if findings:
        print("\n".join(findings), file=sys.stderr)
        return 1
    print("Public C++ source is independent of board identifiers")
    return 0


if __name__ == "__main__":
    sys.exit(main())
