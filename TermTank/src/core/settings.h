#pragma once

#include <optional>

#include "board_description.h"
#include "features.h"
#include "language.h"

namespace tt {

inline constexpr uint8_t kStandardBrightness = 65;
inline constexpr uint8_t kBrightnessLevels[]{35, kStandardBrightness, 90};
inline constexpr uint8_t kAutomaticBrightnessLevel = 3;
inline constexpr uint8_t kPrismBrightnessLevels[]{70, 95, 100};

struct Settings {
    uint8_t theme{};
    uint8_t prism_viewport_scale = 100;
    bool prism_enabled{};
    bool prism_mirror_h{};
    bool prism_mirror_v = true;
    bool sonar_visible = true;
    bool clock_enabled{};
    bool ntp_enabled{};
    Language language = Language::Chinese;
    int16_t utc_offset_minutes = 8 * 60;
    uint16_t clock_minutes = 12 * 60;
    uint8_t brightness_level = kAutomaticBrightnessLevel;
    uint8_t prism_brightness_level = 1;
    bool smart_night = true;

    bool operator==(const Settings&) const = default;
};

inline constexpr Settings default_settings_for(const BoardProfile& profile)
{
    Settings settings{};
    settings.theme = profile.scene.default_theme;
    if (profile.render.prism_brightness_pct == kPrismBrightnessLevels[2]) {
        settings.prism_brightness_level = 2;
    }
    return settings;
}

inline constexpr uint8_t prism_brightness_for(const Settings& settings)
{
    const auto level = settings.prism_brightness_level;
    return kPrismBrightnessLevels[level < 3 ? level : 1];
}

inline constexpr uint8_t brightness_for(const Settings& settings, const Features& features,
                                        std::optional<unsigned> local_minutes)
{
    if (!settings.prism_enabled && settings.brightness_level < kAutomaticBrightnessLevel) {
        return kBrightnessLevels[settings.brightness_level];
    }
    const auto normal = settings.prism_enabled ? prism_brightness_for(settings) : kStandardBrightness;
    if (!local_minutes || *local_minutes >= 24 * 60 ||
        (*local_minutes >= 7 * 60 && *local_minutes < 19 * 60)) {
        return normal;
    }
    if (!features.smart_night) {
        return settings.prism_enabled ? normal : 30;
    }
    if (!settings.smart_night) {
        return normal;
    }
    const bool late = *local_minutes < 7 * 60 || *local_minutes >= 23 * 60;
    return settings.prism_enabled ? (late ? 35 : 70) : (late ? 15 : 30);
}

}
