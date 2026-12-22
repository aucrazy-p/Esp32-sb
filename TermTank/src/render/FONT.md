# TermTank glyph atlases

| Use | Source font | Cell dimensions | Coverage |
| --- | --- | --- | --- |
| AMOLED menu | [Fusion Pixel 12px Mono zh-Hans 2026.11.10](https://github.com/TakWolf/fusion-pixel-font/releases/tag/2026.11.10) | 12×12 for Chinese and full-width punctuation, 6×12 for ASCII and compact symbols, rendered at 2× or 3× | 1-bit |
| LCD menu | [GNU Unifont 18.0.01](https://unifoundry.com/pub/unifont/unifont-18.0.01/font-builds/) | 16×16 for Chinese and full-width punctuation, 8×16 for ASCII and compact symbols, rendered at 1× | 1-bit |
| Aquarium and HUD ASCII | [JetBrains Mono Medium 2.304](https://github.com/JetBrains/JetBrainsMono/tree/v2.304/fonts/ttf) | 12×18 AMOLED, 9×13 LCD and HUD | 4-bit with a one-pixel halo for AMOLED and prism mode |
| Clock summary | [Noto Sans CJK SC Regular 2.004](https://github.com/notofonts/noto-cjk/blob/Sans2.004/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf) | 16×16 | 2-bit |
| Clock digits | [Playfair Display Regular 1.203](https://github.com/google/fonts/tree/1e1aa08e994ff7db50116e86ccc7b52a4e4ae5b8/ofl/playfairdisplay) | 63-pixel AMOLED line, 39-pixel LCD line | 2-bit, fixed-width lining digits and a narrower colon |

The generated font data is distributed under SIL Open Font License 1.1. The [Fusion Pixel license](OFL-FusionPixel.txt) includes the upstream dependency notices. See also [GNU Unifont](OFL-Unifont.txt), [JetBrains Mono](OFL-JetBrainsMono.txt), [Noto Sans CJK](OFL-NotoSansCJK.txt), and [Playfair Display](OFL-PlayfairDisplay.txt).

The generator scans C++ literals in the species and theme tables, the ecosystem source, and the UI and renderer sources. It rejects missing or blank menu glyphs. The AMOLED atlas includes narrow replacements for some menu symbols. Each menu glyph is stored as one continuous row-major bitmap with the least significant bit first in each byte. A full-width 12×12 glyph occupies 18 bytes. Each ESP firmware links its target's menu atlas. The multi-board Host simulator links both. The scene's mono and clock atlases use lossless row masks.

Use Python and Pillow to regenerate the menu atlases in `glyphs.h`. This command preserves the compiled aquarium, clock, and HUD glyph data.

```sh
python scripts/generate_glyphs.py \
  /path/to/fusion-pixel-12px-monospaced-zh_hans.otf \
  /path/to/unifont-18.0.01.otf
```

To regenerate the scene atlases too, add the following arguments and use a Pillow build with `libraqm` for Playfair Display's OpenType lining figures.

```sh
--scene-fonts /path/to/NotoSansCJKsc-Regular.otf \
  /path/to/JetBrainsMono-Medium.ttf '/path/to/PlayfairDisplay[wght].ttf'
```
