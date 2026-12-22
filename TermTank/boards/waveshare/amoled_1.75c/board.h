#pragma once

#include "board_description.h"

namespace tt::boards::amoled_1_75c {

inline constexpr BoardHardware hardware{
    .type = BOARD_AMOLED_1_75C,
    .vendor = "Waveshare",
    .model_name = "ESP32-S3-Touch-AMOLED-1.75C",
    .display_name = "AMOLED-1.75C",
    .firmware_slug = "amoled_1_75c",
    .native_width = 466,
    .native_height = 466,
    .shape = SCREEN_SHAPE_ROUND,
    .width_mm = 44.5f,
    .height_mm = 44.5f,
    .is_amoled = true,
    .brightness_control = BrightnessControl::Panel,
    .touch_points = 1,
    .feed_key_label = "BOOT",
    .power_key = PowerKey::Pmic,
    .has_imu = true,
    .battery_supported = true,
    .can_power_off = true,
    .psram_mib = 8,
};

inline constexpr BoardProfile profile = [] {
    BoardProfile board{.hardware = hardware};
    board.ui.menu_hot_width_px = 156;
    board.ui.menu_hot_height_px = 48;
    board.scene.show_sonar_ring = true;
    board.scene.safe_margin_px = 24;
    board.scene.sand_height_px = 26;
    board.scene.max_fish_cap = 12;
    board.scene.capacity_halves = 18;
    board.scene.seaweed_clusters = 11;
    board.scene.seahorse_weed_ratio = 0.42f;
    return board;
}();

}
