#ifndef TERMTANK_THEME_PALETTES_H
#define TERMTANK_THEME_PALETTES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TT_RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

typedef enum {
    THEME_CYBER_NEON = 0,
    THEME_TERMINAL_GREEN,
    THEME_DEEP_OCEAN,
    THEME_AMBER_RETRO,
    THEME_COUNT
} ThemeId;

typedef enum {
    COLOR_SLOT_PRIMARY = 0,
    COLOR_SLOT_SECONDARY,
    COLOR_SLOT_ACCENT,
    COLOR_SLOT_CORAL,
    COLOR_SLOT_GOLD,
    COLOR_SLOT_COUNT
} ColorSlot;

typedef struct {
    ThemeId     id;
    const char* name_cn;
    const char* name_en;

    uint16_t    bg_amoled;
    uint16_t    bg_lcd_top;
    uint16_t    bg_lcd_bottom;
    uint16_t    scanline_tint;

    uint16_t    slots[COLOR_SLOT_COUNT];

    uint16_t    seaweed_base;
    uint16_t    seaweed_tip;
    uint16_t    sand_color;
    uint16_t    bubble_color;
    uint16_t    food_color;
    uint16_t    clock_color;
    uint16_t    hud_text;
    uint16_t    hud_muted;
    uint16_t    menu_bg;
    uint16_t    menu_card_bg;
    uint16_t    menu_card_active;
} ThemePalette;

static const ThemePalette TT_THEMES[THEME_COUNT] = {
    {
        .id               = THEME_CYBER_NEON,
        .name_cn          = "赛博霓虹",
        .name_en          = "Cyber Neon",
        .bg_amoled        = TT_RGB565(0, 0, 0),
        .bg_lcd_top       = TT_RGB565(4, 22, 32),
        .bg_lcd_bottom    = TT_RGB565(10, 46, 58),
        .scanline_tint    = TT_RGB565(2, 12, 18),
        .slots = {
            TT_RGB565(0, 245, 212),
            TT_RGB565(76, 201, 240),
            TT_RGB565(199, 125, 255),
            TT_RGB565(255, 93, 143),
            TT_RGB565(255, 209, 102)
        },
        .seaweed_base     = TT_RGB565(16, 148, 120),
        .seaweed_tip      = TT_RGB565(56, 229, 77),
        .sand_color       = TT_RGB565(54, 72, 86),
        .bubble_color     = TT_RGB565(140, 235, 245),
        .food_color       = TT_RGB565(255, 218, 121),
        .clock_color      = TT_RGB565(228, 220, 200),
        .hud_text         = TT_RGB565(220, 245, 242),
        .hud_muted        = TT_RGB565(42, 74, 84),
        .menu_bg          = TT_RGB565(8, 12, 16),
        .menu_card_bg     = TT_RGB565(18, 26, 34),
        .menu_card_active = TT_RGB565(0, 245, 212)
    },

    {
        .id               = THEME_TERMINAL_GREEN,
        .name_cn          = "极客终端",
        .name_en          = "Terminal",
        .bg_amoled        = TT_RGB565(0, 0, 0),
        .bg_lcd_top       = TT_RGB565(4, 20, 10),
        .bg_lcd_bottom    = TT_RGB565(8, 38, 18),
        .scanline_tint    = TT_RGB565(2, 10, 5),
        .slots = {
            TT_RGB565(57, 255, 20),
            TT_RGB565(0, 230, 118),
            TT_RGB565(167, 255, 131),
            TT_RGB565(118, 255, 3),
            TT_RGB565(204, 255, 144)
        },
        .seaweed_base     = TT_RGB565(20, 110, 42),
        .seaweed_tip      = TT_RGB565(57, 255, 20),
        .sand_color       = TT_RGB565(24, 68, 34),
        .bubble_color     = TT_RGB565(140, 255, 160),
        .food_color       = TT_RGB565(210, 255, 120),
        .clock_color      = TT_RGB565(160, 255, 170),
        .hud_text         = TT_RGB565(180, 255, 190),
        .hud_muted        = TT_RGB565(28, 72, 36),
        .menu_bg          = TT_RGB565(4, 12, 6),
        .menu_card_bg     = TT_RGB565(12, 28, 16),
        .menu_card_active = TT_RGB565(57, 255, 20)
    },

    {
        .id               = THEME_DEEP_OCEAN,
        .name_cn          = "深海静谧",
        .name_en          = "Deep Ocean",
        .bg_amoled        = TT_RGB565(0, 0, 0),
        .bg_lcd_top       = TT_RGB565(3, 18, 38),
        .bg_lcd_bottom    = TT_RGB565(10, 42, 74),
        .scanline_tint    = TT_RGB565(2, 10, 22),
        .slots = {
            TT_RGB565(72, 202, 228),
            TT_RGB565(144, 224, 239),
            TT_RGB565(157, 78, 221),
            TT_RGB565(100, 223, 223),
            TT_RGB565(202, 240, 248)
        },
        .seaweed_base     = TT_RGB565(18, 92, 118),
        .seaweed_tip      = TT_RGB565(72, 202, 228),
        .sand_color       = TT_RGB565(32, 60, 84),
        .bubble_color     = TT_RGB565(190, 240, 255),
        .food_color       = TT_RGB565(173, 232, 244),
        .clock_color      = TT_RGB565(202, 240, 248),
        .hud_text         = TT_RGB565(202, 240, 248),
        .hud_muted        = TT_RGB565(34, 68, 98),
        .menu_bg          = TT_RGB565(4, 12, 22),
        .menu_card_bg     = TT_RGB565(12, 28, 46),
        .menu_card_active = TT_RGB565(72, 202, 228)
    },

    {
        .id               = THEME_AMBER_RETRO,
        .name_cn          = "琥珀微光",
        .name_en          = "Amber Retro",
        .bg_amoled        = TT_RGB565(0, 0, 0),
        .bg_lcd_top       = TT_RGB565(22, 12, 4),
        .bg_lcd_bottom    = TT_RGB565(42, 22, 6),
        .scanline_tint    = TT_RGB565(12, 6, 2),
        .slots = {
            TT_RGB565(255, 183, 3),
            TT_RGB565(251, 133, 0),
            TT_RGB565(255, 214, 112),
            TT_RGB565(232, 93, 4),
            TT_RGB565(255, 234, 167)
        },
        .seaweed_base     = TT_RGB565(138, 76, 12),
        .seaweed_tip      = TT_RGB565(255, 183, 3),
        .sand_color       = TT_RGB565(76, 46, 18),
        .bubble_color     = TT_RGB565(255, 220, 145),
        .food_color       = TT_RGB565(255, 240, 180),
        .clock_color      = TT_RGB565(255, 214, 112),
        .hud_text         = TT_RGB565(255, 224, 160),
        .hud_muted        = TT_RGB565(92, 56, 20),
        .menu_bg          = TT_RGB565(14, 8, 4),
        .menu_card_bg     = TT_RGB565(30, 18, 8),
        .menu_card_active = TT_RGB565(255, 183, 3)
    }
};

#ifdef __cplusplus
}
#endif

#endif
