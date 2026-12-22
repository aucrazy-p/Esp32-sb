#pragma once

#include "board_description.h"

namespace tt::boards::lcd_3_49 {

inline constexpr BoardHardware hardware{
    .type = BOARD_LCD_3_49,
    .vendor = "Waveshare",
    .model_name = "ESP32-S3-Touch-LCD-3.49",
    .display_name = "LCD-3.49",
    .firmware_slug = "lcd_3_49",
    .native_width = 172,
    .native_height = 640,
    .rotation = 1,
    .width_mm = 85.5f,
    .height_mm = 23.f,
    .brightness_control = BrightnessControl::Pwm,
    .touch_points = 1,
    .feed_key_label = "BOOT",
    .power_key = PowerKey::Gpio,
    .has_imu = true,
    .battery_supported = true,
    .battery_voltage_only = true,
    .psram_mib = 8,
};

inline constexpr BoardProfile profile = [] {
    BoardProfile board{.hardware = hardware};
    board.ui.menu_hot_width_px = 180;
    board.ui.menu_hot_height_px = 36;
    board.scene.has_wide_aquascape = true;
    board.scene.char_w = 9;
    board.scene.char_h = 13;
    board.scene.safe_margin_px = 14;
    board.scene.sand_height_px = 18;
    board.scene.seaweed_clusters = 12;
    board.scene.prism_square_crop = true;
    board.scene.prism_default_vp_w = 172;
    board.render.clear_tank_for_menu = true;
    return board;
}();

}
