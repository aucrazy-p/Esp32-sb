#pragma once

#include <cstdint>
#include <optional>

#include "core/battery.h"
#include "core/features.h"
#include "esp_err.h"

namespace tt {

struct BoardInitResult {
    BoardInitResult(esp_err_t status, RuntimeCaps capabilities = {}, esp_err_t (*shutdown)() = nullptr)
        : error(status), caps(capabilities), power_off(shutdown) {}

    esp_err_t error;
    RuntimeCaps caps;
    esp_err_t (*power_off)();
};

struct BoardDimensions {
    int width;
    int height;
};

struct TouchSample {
    bool pressed;
    int x;
    int y;
    bool release_position{};
    bool cancelled{};
};

struct ButtonSample {
    bool feed{};
    bool power{};
    bool key{};  // Dedicated KEY / PLUS button (GPIO4 on lcd_1.54)
};

class Canvas;

class BoardHal {
public:
    BoardInitResult init();
    BoardDimensions dimensions() const;
    TouchSample read_touch();
    ButtonSample read_buttons();
    std::optional<BatteryStatus> read_battery();

    bool read_prism_tap(bool visible, bool prism);
    // Steering tilt in [-1, 1] for the holographic Christmas tree scene.
    float read_tilt();

    // The framebuffer may be reused after return. A null damage source requests a full refresh.
    esp_err_t present(const uint16_t* pixels, const Canvas* damage = nullptr);
    esp_err_t set_brightness(uint8_t percent);
    esp_err_t set_display_on(bool on);
};

}  // namespace tt
