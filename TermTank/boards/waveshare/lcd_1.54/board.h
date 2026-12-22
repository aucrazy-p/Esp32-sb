#pragma once

#include "board_description.h"

namespace tt::boards::lcd_1_54 {

inline constexpr BoardHardware hardware{
    .vendor = "Waveshare",
    .model_name = "ESP32-S3-Touch-LCD-1.54",
    .display_name = "LCD-1.54",
    .firmware_slug = "lcd_1.54",
    .native_width = 240,
    .native_height = 240,
    .width_mm = 27.72f,
    .height_mm = 27.72f,
    .brightness_control = BrightnessControl::Pwm,
    .touch_points = 1,
    .feed_key_label = "BOOT",
    .power_key = PowerKey::Gpio,
    .has_imu = true,
    .battery_supported = true,
    .can_power_off = true,
    .psram_mib = 8,
};

inline constexpr BoardProfile profile = [] {
    BoardProfile board{.hardware = hardware};
    board.render.asynchronous_present = true;
    board.render.retain_damage_history = true;
    return board;
}();

}
