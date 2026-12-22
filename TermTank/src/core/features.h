#pragma once

#include "board_description.h"

namespace tt {

struct RuntimeCaps {
    bool touch{};
    bool imu{};
    bool asynchronous_present{};
};

struct Features {
    bool touch{};
    bool prism{};
    bool knock_feed{};
    bool brightness{};
    bool smart_night{};
    bool sonar{};
    bool keyboard{};
    bool standalone_qr{};
};

constexpr RuntimeCaps simulated_caps_for(const BoardHardware& hardware)
{
    return {.touch = hardware.touch_points != 0, .imu = hardware.has_imu};
}

constexpr Features features_for(const BoardProfile& board, const RuntimeCaps& caps)
{
    constexpr float minimum_key_width_mm = 44.f * 44.5f / 466.f;
    constexpr float minimum_key_height_mm = 52.f * 39.f / 480.f;
    constexpr int minimum_qr_extent_px = 165;
    const auto& hardware = board.hardware;
    const auto& ui = board.ui;
    const bool touch = caps.touch && hardware.touch_points != 0;
    const bool prism = hardware.feed_key_label && hardware.feed_key_label[0];
    const float key_width_mm = ui.keyboard_key_width_px * hardware.width_mm / ui.ref_width;
    const float key_height_mm = ui.keyboard_key_height_px * hardware.height_mm / ui.ref_height;
    const int qr_width = ui.qr_width_px * hardware.width() / ui.ref_width;
    const int qr_height = ui.qr_height_px * hardware.height() / ui.ref_height;
    return {
        .touch = touch,
        .prism = prism,
        .knock_feed = prism && caps.imu && hardware.has_imu,
        .brightness = hardware.brightness_control != BrightnessControl::None,
        .smart_night = hardware.is_amoled && hardware.brightness_control != BrightnessControl::None,
        .sonar = board.scene.show_sonar_ring,
        .keyboard = touch && key_width_mm >= minimum_key_width_mm && key_height_mm >= minimum_key_height_mm,
        .standalone_qr = qr_width < minimum_qr_extent_px || qr_height < minimum_qr_extent_px,
    };
}

}
