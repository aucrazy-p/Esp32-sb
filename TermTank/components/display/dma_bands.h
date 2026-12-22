// SPDX-FileCopyrightText: 2025-2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"

namespace tt::display {

inline uint16_t* allocate_dma_pixels(size_t pixel_count)
{
    return static_cast<uint16_t*>(heap_caps_aligned_alloc(64, pixel_count * sizeof(uint16_t),
                                                          MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
}

inline esp_err_t drain_transfer(esp_lcd_panel_io_handle_t io)
{
    // ESP-IDF drains queued color transfers before parameter writes. Command -1 skips sending a command.
    return esp_lcd_panel_io_tx_param(io, -1, nullptr, 0);
}

class DmaBands {
public:
    esp_err_t allocate(size_t pixel_count)
    {
        auto* first = allocate_dma_pixels(pixel_count);
        if (!first) {
            return ESP_ERR_NO_MEM;
        }
        auto* second = allocate_dma_pixels(pixel_count);
        if (!second) {
            heap_caps_free(first);
            return ESP_ERR_NO_MEM;
        }
        bands_[0] = first;
        bands_[1] = second;
        return ESP_OK;
    }

    uint16_t* band_for(size_t index) const { return bands_[index % 2]; }

private:
    uint16_t* bands_[2]{};
};

inline void copy_swapped_pixels(uint16_t* destination, const uint16_t* source, int count,
                                int destination_stride, int source_stride)
{
    for (int index = 0; index < count; ++index) {
        destination[index * destination_stride] = __builtin_bswap16(source[index * source_stride]);
    }
}

}
