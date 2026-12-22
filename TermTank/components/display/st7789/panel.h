#pragma once

#include <algorithm>
#include <span>

#include "components/display/dma_bands.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "render/canvas_rgb565.h"

namespace tt::display {

inline esp_err_t present_st7789(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io,
                                int width, int height, const uint16_t* pixels, const Canvas* canvas)
{
    const auto damage = canvas ? canvas->damage_tile_rows() : std::span<const uint32_t>{};
    const auto draw_rows = [&](int top, int bottom) {
        return esp_lcd_panel_draw_bitmap(panel, 0, top, width, bottom, pixels + top * width);
    };
    esp_err_t result = ESP_OK;
    if (damage.empty()) {
        result = draw_rows(0, height);
    } else {
        size_t row = 0;
        while (row < damage.size() && result == ESP_OK) {
            const auto next = std::find_if(damage.begin() + row, damage.end(),
                                           [](uint32_t tiles) { return tiles != 0; });
            if (next == damage.end()) {
                break;
            }
            const auto end = std::find(next, damage.end(), 0u);
            const int top = (next - damage.begin()) * Canvas::tile_height;
            const int bottom = std::min<int>((end - damage.begin()) * Canvas::tile_height, height);
            result = draw_rows(top, bottom);
            row = end - damage.begin();
        }
    }
    const auto drained = drain_transfer(io);
    return result == ESP_OK ? drained : result;
}

}
