#pragma once

#include "board_description.h"

namespace tt::boards::amoled_2_16 {

inline constexpr BoardHardware hardware{
    .type = BOARD_AMOLED_2_16,
    .vendor = "Waveshare",
    .model_name = "ESP32-S3-Touch-AMOLED-2.16",
    .display_name = "AMOLED-2.16",
    .firmware_slug = "amoled_2_16",
    .native_width = 480,
    .native_height = 480,
    .rotation = 1,
    .width_mm = 39.f,
    .height_mm = 39.f,
    .is_amoled = true,
    .brightness_control = BrightnessControl::Panel,
    .touch_points = 5,
    .feed_key_label = "KEY3",
    .power_key = PowerKey::Pmic,
    .has_imu = true,
    .battery_supported = true,
    .can_power_off = true,
    .psram_mib = 8,
};

inline constexpr BoardProfile profile = [] {
    BoardProfile board{.hardware = hardware};
    board.ui.menu_hot_width_px = 174;
    board.ui.menu_hot_height_px = 48;
    board.render.frame_interval_us = 16'667;
    board.scene.use_square_weed_heights = true;
    board.render.use_surface_caustics = true;
    board.render.tint_distant_weeds = true;
    board.render.retain_damage_history = true;
    return board;
}();

}
