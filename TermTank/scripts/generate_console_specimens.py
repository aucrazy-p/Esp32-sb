import argparse
import ctypes
import sys
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "sim"))

import run  # noqa: E402

CELL_WIDTH = 176
CELL_HEIGHT = 96
THEMES = 4
SPECIES = 12
OUTPUT = ROOT / "src/sys/console_specimens.png"


def render_sheet(lib):
    from PIL import Image

    lib.sim_render_specimen.argtypes = [ctypes.c_int] * 4 + [ctypes.POINTER(ctypes.c_uint16)]
    lib.sim_render_specimen.restype = ctypes.c_int
    sheet = Image.new("RGB", (CELL_WIDTH * SPECIES, CELL_HEIGHT * THEMES))
    buffer = (ctypes.c_uint16 * (CELL_WIDTH * CELL_HEIGHT))()
    for theme in range(THEMES):
        for species in range(SPECIES):
            if not lib.sim_render_specimen(theme, species, CELL_WIDTH, CELL_HEIGHT, buffer):
                raise SystemExit(f"Simulator rejected theme {theme} species {species}")
            pixels = array("H", bytes(buffer))
            rgb = bytearray(3 * len(pixels))
            rgb[0::3] = bytes((v >> 11) * 255 // 31 for v in pixels)
            rgb[1::3] = bytes((v >> 5 & 63) * 255 // 63 for v in pixels)
            rgb[2::3] = bytes((v & 31) * 255 // 31 for v in pixels)
            cell = Image.frombytes("RGB", (CELL_WIDTH, CELL_HEIGHT), bytes(rgb))
            sheet.paste(cell, (species * CELL_WIDTH, theme * CELL_HEIGHT))
    return sheet.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)


def main():
    parser = argparse.ArgumentParser(description="Render device specimen art into the web console sprite sheet.")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    parser.add_argument("--check", action="store_true", help="Fail if the committed sheet is stale.")
    args = parser.parse_args()
    if run.needs_build():
        run.build_library()
    sheet = render_sheet(run.load_library())
    if args.check:
        from PIL import Image, ImageChops

        committed = Image.open(args.output).convert("RGB")
        if committed.size != sheet.size or ImageChops.difference(committed, sheet.convert("RGB")).getbbox():
            raise SystemExit(f"{args.output} is stale; run scripts/generate_console_specimens.py")
        print(f"{args.output} is current")
        return
    sheet.save(args.output, optimize=True)
    print(f"Wrote {args.output} ({args.output.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
