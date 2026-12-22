#pragma once

#include <cstdint>

#include "theme_palettes.h"

enum BoardType : uint8_t {
    BOARD_AMOLED_2_16 = 0,
    BOARD_AMOLED_1_75C,
    BOARD_LCD_3_49,
    BOARD_CUSTOM,
};

enum ScreenShape : uint8_t {
    SCREEN_SHAPE_RECT,
    SCREEN_SHAPE_ROUND,
};

enum MenuLayoutType : uint8_t {
    MENU_LAYOUT_GRID_2X2,
    MENU_LAYOUT_ROUND_SINGLE_CARD,
    MENU_LAYOUT_WIDE_4COL,
    MENU_LAYOUT_COMPACT_SQUARE,
};

enum class BrightnessControl : uint8_t {
    None,
    Panel,
    Pwm,
};

enum class PowerKey : uint8_t {
    None,
    Gpio,
    Pmic,
};

struct BoardHardware {
    BoardType type = BOARD_CUSTOM;
    const char* vendor{};
    const char* model_name{};
    const char* display_name{};
    const char* firmware_slug{};
    uint16_t native_width{};
    uint16_t native_height{};
    uint8_t rotation{};
    ScreenShape shape = SCREEN_SHAPE_RECT;
    uint16_t corner_radius_px{};
    float width_mm{};
    float height_mm{};
    bool is_amoled{};
    BrightnessControl brightness_control{};
    uint8_t touch_points{};
    const char* feed_key_label{};
    PowerKey power_key{};
    bool has_imu{};
    uint8_t imu_rotation{};
    float imu_tap_z_delta_g = 0.60f;
    float imu_tap_z_ratio = 2.5f;
    bool battery_supported{};
    bool battery_voltage_only{};
    bool can_power_off{};
    uint8_t psram_mib{};

    constexpr uint16_t width() const { return rotation % 2 ? native_height : native_width; }
    constexpr uint16_t height() const { return rotation % 2 ? native_width : native_height; }
};

struct UiPreset {
    MenuLayoutType menu_layout{};
    uint16_t ref_width{};
    uint16_t ref_height{};
    bool compact{};
    uint16_t menu_hot_width_px{};
    uint16_t menu_hot_height_px{};
    uint16_t keyboard_key_width_px{};
    uint16_t keyboard_key_height_px{};
    uint16_t qr_width_px{};
    uint16_t qr_height_px{};
};

struct ScenePreset {
    bool has_wide_aquascape{};
    bool use_square_weed_heights{};
    bool show_sonar_ring{};
    uint8_t char_w = 12;
    uint8_t char_h = 18;
    uint16_t safe_margin_px = 16;
    uint16_t sand_height_px = 24;
    uint8_t max_fish_cap = 16;
    uint8_t capacity_halves = 24;
    uint8_t seaweed_clusters = 9;
    float seahorse_weed_ratio = 0.60f;
    bool prism_square_crop{};
    uint16_t prism_default_vp_w{};
    uint16_t prism_default_vp_h{};
    ThemeId default_theme = THEME_CYBER_NEON;
};

struct RenderPreset {
    int64_t frame_interval_us = 20'000;
    bool asynchronous_present{};
    bool clear_tank_for_menu{};
    bool use_water_gradient{};
    bool use_surface_caustics{};
    bool tint_distant_weeds{};
    bool retain_damage_history{};
    uint8_t prism_brightness_pct = 100;
    uint16_t pixel_shift_interval_sec{};
    uint8_t pixel_shift_max_px{};
};

constexpr UiPreset recommended_ui(const BoardHardware& hardware)
{
    const auto width = hardware.width();
    const auto height = hardware.height();
    const bool round = hardware.shape == SCREEN_SHAPE_ROUND;
    const bool wide = width >= 2 * height;
    const bool small_square = !round && width == height && hardware.width_mm < 30.f && hardware.height_mm < 30.f;
    if (small_square) {
        return {
            .menu_layout = MENU_LAYOUT_COMPACT_SQUARE,
            .ref_width = 240,
            .ref_height = 240,
            .compact = true,
            .menu_hot_width_px = 132,
            .menu_hot_height_px = 62,
            .keyboard_key_width_px = 30,
            .keyboard_key_height_px = 26,
            .qr_width_px = 132,
            .qr_height_px = 132,
        };
    }
    return {
        .menu_layout = wide ? MENU_LAYOUT_WIDE_4COL : round ? MENU_LAYOUT_ROUND_SINGLE_CARD : MENU_LAYOUT_GRID_2X2,
        .ref_width = width,
        .ref_height = height,
        .compact = hardware.height_mm < 30.f,
        .menu_hot_width_px = static_cast<uint16_t>(width / 3),
        .menu_hot_height_px = static_cast<uint16_t>(height / 10),
        .keyboard_key_width_px = static_cast<uint16_t>(wide ? 61 : round ? 44 : 60),
        .keyboard_key_height_px = static_cast<uint16_t>(wide ? 34 : round ? 45 : 52),
        .qr_width_px = static_cast<uint16_t>(wide ? 165 : round ? 176 : 174),
        .qr_height_px = static_cast<uint16_t>(wide ? 172 : 176),
    };
}

constexpr ScenePreset recommended_scene(const UiPreset& ui)
{
    if (ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE) {
        return {
            .char_w = 9,
            .char_h = 13,
            .safe_margin_px = 8,
            .sand_height_px = 14,
            .max_fish_cap = 8,
            .capacity_halves = 12,
            .seaweed_clusters = 6,
            .prism_default_vp_w = ui.ref_width,
            .prism_default_vp_h = ui.ref_height,
        };
    }
    return {.prism_default_vp_w = ui.ref_width, .prism_default_vp_h = ui.ref_height};
}

constexpr RenderPreset recommended_render(const BoardHardware& hardware)
{
    return {
        .asynchronous_present = hardware.is_amoled && hardware.psram_mib >= 8,
        .use_water_gradient = !hardware.is_amoled,
        .prism_brightness_pct = static_cast<uint8_t>(hardware.is_amoled ? 95 : 100),
        .pixel_shift_interval_sec = static_cast<uint16_t>(hardware.is_amoled ? 60 : 0),
        .pixel_shift_max_px = static_cast<uint8_t>(hardware.is_amoled ? 2 : 0),
    };
}

struct BoardProfile {
    BoardHardware hardware;
    UiPreset ui = recommended_ui(hardware);
    ScenePreset scene = recommended_scene(ui);
    RenderPreset render = recommended_render(hardware);
};

inline constexpr unsigned kSquareWeedSlots = 9;
inline constexpr unsigned kRoundWeedSlots = 11;
inline constexpr unsigned kWideWeedSlots = 12;

constexpr unsigned weed_slot_capacity(const BoardProfile& board)
{
    if (board.hardware.shape == SCREEN_SHAPE_ROUND) {
        return kRoundWeedSlots;
    }
    return board.scene.has_wide_aquascape ? kWideWeedSlots : kSquareWeedSlots;
}
