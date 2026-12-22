#pragma once

#include <algorithm>
#include <atomic>
#include <utility>

#include "bsp/board_hal.h"
#include "esp_lcd_touch.h"

namespace tt::touch {

class Cst816Touch {
public:
    esp_err_t attach(esp_lcd_touch_handle_t handle)
    {
        const auto result = esp_lcd_touch_register_interrupt_callback_with_data(handle, on_interrupt, this);
        if (result == ESP_OK) {
            handle_ = handle;
        }
        return result;
    }

    TouchSample read(BoardDimensions size)
    {
        if (!handle_ || (!irq_.exchange(false, std::memory_order_relaxed) && !pressed_)) {
            return {};
        }

        esp_lcd_touch_point_data_t point{};
        uint8_t count = 0;
        if (esp_lcd_touch_read_data(handle_) != ESP_OK ||
            esp_lcd_touch_get_data(handle_, &point, &count, 1) != ESP_OK) {
            return {false, 0, 0, false, std::exchange(pressed_, false)};
        }
        pressed_ = count != 0;
        if (!pressed_) {
            return {};
        }
        return {true, std::min<int>(point.x, size.width - 1), std::min<int>(point.y, size.height - 1)};
    }

private:
    static void on_interrupt(esp_lcd_touch_handle_t handle)
    {
        auto& touch = *static_cast<Cst816Touch*>(handle->config.user_data);
        touch.irq_.store(true, std::memory_order_relaxed);
    }

    esp_lcd_touch_handle_t handle_{};
    std::atomic<bool> irq_{};
    bool pressed_{};
};

}
