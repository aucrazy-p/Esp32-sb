#!/usr/bin/env python3

import argparse
from math import ceil
from pathlib import Path
import re

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[1]
MONO_SYMBOLS = "°·×‹›"
ASCII_CHARACTERS = "".join(map(chr, range(32, 127)))
MONO_CHARACTERS = ASCII_CHARACTERS + MONO_SYMBOLS
UI_NARROW_SYMBOLS = "°·×‹›−◆⇄⇅→"
FUSION_PIXEL_SYMBOLS = {
    "·": ("##", "##"),
    "‹": ("...#", "..#.", ".#..", "#...", ".#..", "..#.", "...#"),
    "›": ("#...", ".#..", "..#.", "...#", "..#.", ".#..", "#..."),
    "−": ("#####",),
    "◆": ("..#..", ".###.", "#####", ".###.", "..#.."),
    "⇄": ("...#..", "....#.", "######", "....#.", "......", ".#....", "######", ".#....", "..#..."),
    "⇅": (".#....", "###.#.", ".#..#.", ".#..#.", ".#.###", "....#."),
    "→": ("...#..", "....#.", "######", "....#.", "...#.."),
}
CLOCK_CHARACTERS = "0123456789:"
CLOCK_FEATURES = ["lnum"]
CPP_TOKENS = re.compile(r'''//[^\n]*|/\*.*?\*/|"((?:[^"\\\r\n]|\\.)*)"|'((?:[^'\\\r\n]|\\.)*)' ''', re.S | re.X)


def literal_characters(sources):
    characters = set()
    for path in sources:
        source = path.read_text(encoding="utf-8")
        for match in CPP_TOKENS.finditer(source):
            literal = match.group(1) or match.group(2) or ""
            literal = re.sub(r"\\(?:u([0-9a-fA-F]{4})|U([0-9a-fA-F]{8}))",
                             lambda escape: chr(int(escape.group(1) or escape.group(2), 16)), literal)
            characters.update(ch for ch in literal if ord(ch) >= 128)
    return characters


def required_ui_characters():
    sources = [
        ROOT / "include/species.h",
        ROOT / "include/theme_palettes.h",
        ROOT / "src/core/ecosystem.cpp",
        ROOT / "src/sys/provisioning_session.cpp",
    ]
    for directory in (ROOT / "src/ui", ROOT / "src/render"):
        sources.extend(directory.glob("*.cpp"))
        sources.extend(path for path in directory.glob("*.h") if path.name != "glyphs.h")
    return "".join(sorted(literal_characters(sources).difference(UI_NARROW_SYMBOLS)))


def require_glyphs(font, characters):
    missing_mask = bytes(font.getmask("\U0010ffff"))
    missing = [char for char in characters if bytes(font.getmask(char)) == missing_mask]
    if missing:
        raise ValueError(f"{font.getname()} lacks required glyphs: {''.join(missing)}")


def rasterize(font, char, width, height, baseline, features=None):
    left, top, right, bottom = font.getbbox(char, anchor="ls", features=features)
    minimum_baseline = -top
    maximum_baseline = height - bottom
    if minimum_baseline > maximum_baseline or right - left > width:
        raise ValueError(f"{char!r} at {font.size}px exceeds its {width}×{height} cell")
    baseline = min(max(baseline, minimum_baseline), maximum_baseline)
    x = round((width - font.getlength(char, features=features)) / 2)
    x = min(max(x, -left), width - right)
    bitmap = Image.new("L", (width, height))
    ImageDraw.Draw(bitmap).text((x, baseline), char, font=font, fill=255, anchor="ls", features=features)
    return bitmap


def rasterize_scene(fonts, char, size, baseline):
    for font in fonts:
        left, top, right, bottom = font.getbbox(char, anchor="ls")
        if right - left <= size and bottom - top <= size:
            return rasterize(font, char, size, size, baseline)
    raise ValueError(f"{char!r} exceeds its {size}×{size} cell")


def rasterize_pixel(font, char, width, height, symbols):
    if char not in symbols:
        bitmap = rasterize(font, char, width, height, font.getmetrics()[0])
        if char != " " and bitmap.getextrema()[1] < 128:
            raise ValueError(f"{font.getname()} has a blank {char!r} bitmap")
        return bitmap

    rows = symbols[char]
    bitmap = Image.new("L", (width, height))
    for y, row in enumerate(rows, (height - len(rows)) // 2):
        for x, pixel in enumerate(row, (width - len(row)) // 2):
            if pixel == "#":
                bitmap.putpixel((x, y), 255)
    return bitmap


def pack(bitmap, bits, halo=False):
    if bits == 1:
        result = bytearray((bitmap.width * bitmap.height + 7) // 8)
        for index, pixel in enumerate(bitmap.tobytes()):
            if pixel >= 128:
                result[index // 8] |= 1 << (index % 8)
        return result

    pixels_per_byte = 8 // bits
    padding = int(halo)
    width = bitmap.width + 2 * padding
    height = bitmap.height + 2 * padding
    padded = Image.new("L", (width, height))
    padded.paste(bitmap, (padding, padding))
    pixels = padded.load()
    result = []
    for y in range(height):
        row = []
        for x in range(width):
            level = pixels[x, y]
            if halo:
                coverage = (level * 14 + 127) // 255
                if coverage:
                    row.append(coverage + 1)
                    continue
                neighbors = ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1))
                row.append(int(any(0 <= nx < width and 0 <= ny < height and pixels[nx, ny] >= 128
                                   for nx, ny in neighbors)))
            else:
                row.append((level * ((1 << bits) - 1) + 127) // 255)
        for start in range(0, width, pixels_per_byte):
            result.append(sum(coverage << (bits * i)
                              for i, coverage in enumerate(row[start:start + pixels_per_byte])))
    return result


def add_bytes(data, values, indent):
    for start in range(0, len(values), 16):
        row = ", ".join(f"0x{byte:02x}" for byte in values[start:start + 16])
        data.append(f"{indent}{row},")


def add_atlas(data, name, bitmaps, bits):
    glyphs = [pack(bitmap, bits) for bitmap in bitmaps]
    data.append(f"inline constexpr uint8_t {name}[{len(glyphs)}][{len(glyphs[0])}] = {{")
    for glyph in glyphs:
        data.append("    {")
        add_bytes(data, glyph, "        ")
        data.append("    },")
    data.extend(["};", ""])


def add_sparse_atlas(data, name, bitmaps, bits, halo=False):
    offsets = []
    payload = []
    for bitmap in bitmaps:
        offsets.append(len(payload))
        glyph = pack(bitmap, bits, halo)
        stride = len(glyph) // (bitmap.height + 2 * int(halo))
        for start in range(0, len(glyph), stride):
            row = glyph[start:start + stride]
            mask = sum(1 << column for column, byte in enumerate(row) if byte)
            payload.extend(mask.to_bytes((stride + 7) // 8, "little"))
            payload.extend(byte for byte in row if byte)

    if len(payload) > 65535:
        raise ValueError(f"{name} exceeds the 16-bit atlas offset range")
    if len(offsets) > 1:
        data.append(f"inline constexpr uint16_t {name}_offsets[] = {{")
        for start in range(0, len(offsets), 12):
            row = ", ".join(str(offset) for offset in offsets[start:start + 12])
            data.append(f"    {row},")
        data.extend(["};", ""])
    data.append(f"inline constexpr uint8_t {name}[] = {{")
    add_bytes(data, payload, "    ")
    data.extend(["};", ""])


def add_clock_atlas(data, name, path, size, height, baseline):
    font = ImageFont.truetype(path, size)
    require_glyphs(font, CLOCK_CHARACTERS)
    digit_width = ceil(max(font.getlength(c, features=CLOCK_FEATURES) for c in CLOCK_CHARACTERS[:-1])) + 2
    colon_width = ceil(font.getlength(":", features=CLOCK_FEATURES)) + 2
    data.extend([f"inline constexpr int {name}_height = {height};",
                 f"inline constexpr int {name}_digit_width = {digit_width};",
                 f"inline constexpr int {name}_colon_width = {colon_width};", ""])
    digits = [rasterize(font, c, digit_width, height, baseline, CLOCK_FEATURES) for c in CLOCK_CHARACTERS[:-1]]
    add_sparse_atlas(data, f"{name}_digits", digits, bits=2)
    colon = rasterize(font, ":", colon_width, height, baseline, CLOCK_FEATURES)
    add_sparse_atlas(data, f"{name}_colon", [colon], bits=2)


def add_codepoints(data, name, characters):
    data.append(f"inline constexpr uint32_t {name}[] = {{")
    for start in range(0, len(characters), 12):
        row = ", ".join(f"0x{ord(char):04x}" for char in characters[start:start + 12])
        data.append(f"    {row},")
    data.extend(["};", ""])


def add_pixel_atlas(data, name, path, height, wide_characters, symbols):
    font = ImageFont.truetype(path, height)
    narrow_characters = ASCII_CHARACTERS + UI_NARROW_SYMBOLS
    require_glyphs(font, "".join(c for c in narrow_characters + wide_characters if c not in symbols))
    data.extend([f"inline constexpr int ui_{name}_cell = {height};", ""])
    narrow = [rasterize_pixel(font, char, height // 2, height, symbols) for char in narrow_characters]
    wide = [rasterize_pixel(font, char, height, height, symbols) for char in wide_characters]
    add_atlas(data, f"ui_{name}_narrow", narrow, bits=1)
    add_atlas(data, f"ui_{name}_wide", wide, bits=1)


def generate_scene(scene_path, mono_path, clock_path):
    scene_characters = "".join(sorted(literal_characters([ROOT / "src/render/aquarium.cpp"]).difference(MONO_SYMBOLS)))
    data = ["#pragma once", "", "#include <cstdint>", "", "namespace tt {", ""]
    add_codepoints(data, "mono_codepoints", MONO_SYMBOLS)
    add_codepoints(data, "scene_codepoints", scene_characters)
    for name, width, height, size, baseline in (("large", 12, 18, 16, 15), ("small", 9, 13, 12, 11)):
        font = ImageFont.truetype(mono_path, size)
        require_glyphs(font, MONO_CHARACTERS)
        bitmaps = [rasterize(font, char, width, height, baseline) for char in MONO_CHARACTERS]
        add_sparse_atlas(data, f"mono_{name}", bitmaps, bits=4, halo=True)
    scene = ImageFont.truetype(scene_path, 16)
    require_glyphs(scene, scene_characters)
    scene_fonts = [scene, scene.font_variant(size=15), scene.font_variant(size=14)]
    bitmaps = [rasterize_scene(scene_fonts, char, 16, 14) for char in scene_characters]
    add_atlas(data, "scene_small", bitmaps, bits=2)
    add_clock_atlas(data, "clock_large", clock_path, 79, 63, 61)
    add_clock_atlas(data, "clock_small", clock_path, 49, 39, 37)
    return "\n".join(data)


def generate_menu(large_path, small_path):
    ui_characters = required_ui_characters()
    data = []
    add_codepoints(data, "ui_narrow_codepoints", UI_NARROW_SYMBOLS)
    add_codepoints(data, "ui_wide_codepoints", ui_characters)
    add_pixel_atlas(data, "large", large_path, 12, ui_characters, FUSION_PIXEL_SYMBOLS)
    add_pixel_atlas(data, "small", small_path, 16, ui_characters, {})
    data.extend(["}", ""])
    print(f"Checked {len(ASCII_CHARACTERS + UI_NARROW_SYMBOLS) + len(ui_characters)} menu glyphs per atlas.")
    return "\n".join(data)


def main():
    parser = argparse.ArgumentParser(description="Rasterize TermTank's pixel menu glyph atlas.")
    parser.add_argument("large_menu_font", type=Path)
    parser.add_argument("small_menu_font", type=Path)
    parser.add_argument("--scene-fonts", type=Path, nargs=3, metavar=("NOTO", "JETBRAINS", "PLAYFAIR"),
                        help="also rebuild the antialiased scene atlas with Pillow and libraqm")
    args = parser.parse_args()
    output = ROOT / "src/render/glyphs.h"
    if args.scene_fonts:
        scene = generate_scene(*args.scene_fonts) + "\n"
    else:
        existing = output.read_text(encoding="utf-8")
        scene, separator, _ = existing.partition("inline constexpr uint32_t ui_narrow_codepoints[]")
        if not separator:
            parser.error("pass --scene-fonts to initialize a complete glyph header")
    output.write_text(scene + generate_menu(args.large_menu_font, args.small_menu_font), encoding="utf-8")


if __name__ == "__main__":
    main()
