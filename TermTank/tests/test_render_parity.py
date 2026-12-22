import argparse
from hashlib import sha256
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sim"))
import run

from board_registry import firmware_boards


SOURCE = "render/canvas_rgb565.cpp"
FAST_POLYLINE = "-DTT_FAST_POLYLINE"


def firmware_options(board):
    return tuple(filter(None, board.get("source_options", {}).get(SOURCE, "").split(";")))


def render_probe(compiler, folder, name, options, env):
    executable = folder / (name + (".exe" if sys.platform == "win32" else ""))
    capture = folder / f"{name}.rgb565"
    subprocess.run([
        compiler, "-std=gnu++20", "-O2", "-Wall", "-Wextra", "-Werror",
        *options,
        f"-I{folder}", f"-I{run.ROOT / 'src'}",
        str(Path(__file__).with_name("test_render_parity.cpp")),
        str(run.ROOT / "src" / SOURCE),
        "-o", str(executable),
    ], env=env, check=True)
    metrics = subprocess.check_output([str(executable), str(capture)], env=env, text=True)
    return metrics, capture.read_bytes()


def check_link_map(folder, optimized):
    map_file = folder / "termtank.map"
    if not (folder / "termtank.elf").is_file():
        raise FileNotFoundError(folder / "termtank.elf")
    text = map_file.read_text(encoding="utf-8", errors="replace")
    symbol = re.search(
        r"^\s+0x([a-f0-9]+)\s+(?:tt::Canvas::polyline\(|_ZN2tt6Canvas8polylineE)",
        text, re.MULTILINE,
    )
    assert symbol, f"{map_file}: missing linked Canvas::polyline"
    section = ".iram0.text" if optimized else ".flash.text"
    output = re.search(rf"^{re.escape(section)}\s+0x([a-f0-9]+)\s+0x([a-f0-9]+)", text, re.MULTILINE)
    assert output, f"{map_file}: missing {section}"
    address, start, length = (int(value, 16) for value in (symbol[1], output[1], output[2]))
    assert start <= address < start + length, f"{map_file}: Canvas::polyline is outside {section}"
    print(f"{folder.name}: Canvas::polyline at 0x{address:x} in {section}")


def main():
    parser = argparse.ArgumentParser(description="Compare shared glyph rendering with firmware Canvas build options.")
    parser.add_argument("--build-root", type=Path, help="also verify linked firmware placement under this directory")
    args = parser.parse_args()
    compiler = run.find_compiler()
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    folder = run.SIM_DIR / "build/render-parity"
    folder.mkdir(parents=True, exist_ok=True)
    section = "__TEXT,__iram1,regular,pure_instructions" if sys.platform == "darwin" else ".iram1"
    (folder / "esp_attr.h").write_text(f'#define IRAM_ATTR __attribute__((section("{section}")))\n', encoding="ascii")

    reference = render_probe(compiler, folder, "host", (), env)
    digest = sha256(reference[1]).hexdigest()
    print(f"Host glyphs and polyline: {len(reference[1])} bytes | {digest}")
    checked = {}
    for slug, board in firmware_boards().items():
        options = firmware_options(board)
        if options not in checked:
            checked[options] = render_probe(compiler, folder, slug, ("-DESP_PLATFORM", *options), env)
        assert checked[options] == reference, f"{slug}: firmware Canvas options changed glyph metrics or pixels"
        print(f"{slug}: 9 font faces, glyph metrics and polyline match")
        if args.build_root:
            check_link_map(args.build_root / slug, FAST_POLYLINE in options)


if __name__ == "__main__":
    main()
