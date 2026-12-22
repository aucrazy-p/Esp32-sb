#pragma once

#include "board_description.h"

namespace tt::boards::compact_240 {

inline constexpr BoardHardware hardware{
    .vendor = "Virtual",
    .model_name = "Virtual Compact Square 240",
    .display_name = "Compact-240",
    .firmware_slug = "compact_240",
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

inline constexpr BoardProfile profile{.hardware = hardware};

}
