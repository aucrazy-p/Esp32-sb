// SPDX-FileCopyrightText: 2025 Waveshare
// SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

#include "bsp/board_hal.h"
#include "components/display/qspi_panel_io.h"
#include "esp_check.h"
#include "esp_lcd_panel_commands.h"
#include "render/canvas_rgb565.h"

namespace tt::display {

struct Co5300Geometry {
    static constexpr int band_height = 24;
    static constexpr int rotated_damage_band_height = 16;

    BoardDimensions size;
    int column_gap;
    bool rotated_scan;

    constexpr int damage_band_height() const { return rotated_scan ? rotated_damage_band_height : band_height; }
    constexpr size_t band_pixels() const { return size.width * band_height; }
    constexpr size_t window_capacity() const
    {
        const int band = damage_band_height();
        return 2 * ((size.height + band - 1) / band);
    }
};

namespace co5300 {

inline void extend_window(PixelRect& window, PixelRect next)
{
    const int end = std::max(window.y + window.h, next.y + next.h);
    window.w = next.x + next.w - window.x;
    window.y = std::min(window.y, next.y);
    window.h = end - window.y;
}

inline size_t coalesce_windows(std::span<PixelRect> windows, size_t count, size_t band_pixels)
{
    constexpr int window_cost = 700;
    size_t kept = 0;
    for (size_t i = 0; i < count; ++i) {
        const PixelRect next = windows[i];
        size_t match = kept;
        int least_extra = window_cost;
        PixelRect merged{};
        for (size_t j = 0; j < kept; ++j) {
            const auto prior = windows[j];
            if (prior.y + prior.h != next.y) {
                continue;
            }
            const int left = std::min(prior.x, next.x);
            const int right = std::max(prior.x + prior.w, next.x + next.w);
            const PixelRect combined{left, prior.y, right - left, prior.h + next.h};
            const int area = combined.w * combined.h;
            const int extra = area - prior.w * prior.h - next.w * next.h;
            if (area <= static_cast<int>(band_pixels) && extra < least_extra) {
                match = j;
                merged = combined;
                least_extra = extra;
            }
        }
        if (match == kept) {
            windows[kept++] = next;
        } else {
            windows[match] = merged;
        }
    }
    return kept;
}

[[gnu::always_inline]] inline size_t damage_windows(std::span<PixelRect> windows,
                                                    std::span<const uint32_t> damage, int tile_width,
                                                    const Co5300Geometry& geometry)
{
    constexpr int tile_height = Canvas::tile_height;
    static_assert(Co5300Geometry::band_height % tile_height == 0 &&
                  Co5300Geometry::rotated_damage_band_height % tile_height == 0);
    const int damage_band_height = geometry.damage_band_height();
    const auto panel_size = geometry.size;
    size_t count = 0;
    for (int start = 0; start < panel_size.height; start += damage_band_height) {
        const int end = std::min(start + damage_band_height, panel_size.height);
        const size_t first = count;
        constexpr int minimum_gap = 32;
        int widest_gap = minimum_gap - 1;
        const auto add_column = [&](PixelRect column) {
            if (count == first) {
                windows[count++] = column;
                return;
            }
            auto& last = windows[count - 1];
            const int gap = column.x - (last.x + last.w);
            if (gap > widest_gap) {
                widest_gap = gap;
                if (count == first + 2) {
                    extend_window(windows[first], last);
                    --count;
                }
                windows[count++] = column;
            } else {
                extend_window(last, column);
            }
        };

        if (geometry.rotated_scan) {
            const int first_x = (panel_size.width - end) / tile_width;
            const int last_x = (panel_size.width - 1 - start) / tile_width;
            const uint32_t band_mask = (UINT32_MAX << first_x) & (UINT32_MAX >> (31 - last_x));
            for (size_t row = 0; row < damage.size(); ++row) {
                const uint32_t tiles = damage[row] & band_mask;
                if (tiles != 0) {
                    const int top = std::max(start, panel_size.width - (32 - std::countl_zero(tiles)) * tile_width);
                    const int bottom = std::min(end, panel_size.width - std::countr_zero(tiles) * tile_width);
                    const int column = static_cast<int>(row) * tile_height;
                    add_column({column, top, std::min(tile_height, panel_size.height - column), bottom - top});
                }
            }
        } else {
            const auto rows = damage.subspan(start / tile_height, (end - start + tile_height - 1) / tile_height);
            uint32_t active = 0;
            for (const uint32_t mask : rows) {
                active |= mask;
            }
            while (active != 0) {
                const int tile = std::countr_zero(active);
                const uint32_t bit = uint32_t{1} << tile;
                const auto top = std::find_if(rows.begin(), rows.end(), [bit](uint32_t mask) { return mask & bit; });
                const auto bottom = std::find_if(rows.rbegin(), rows.rend(), [bit](uint32_t mask) { return mask & bit; });
                const int y = start + (top - rows.begin()) * tile_height;
                const int y_end = std::min(end, start + static_cast<int>(bottom.base() - rows.begin()) * tile_height);
                const int column = tile * tile_width;
                add_column({column, y, std::min(tile_width, panel_size.width - column), y_end - y});
                active &= active - 1;
            }
        }
    }
    if (geometry.rotated_scan) {
        return coalesce_windows(windows, count, geometry.band_pixels());
    }
    return count;
}

inline void copy_window(uint16_t* staging, const uint16_t* pixels, PixelRect window,
                        const Co5300Geometry& geometry)
{
    const auto panel_size = geometry.size;
    if (geometry.rotated_scan) {
        const int logical_x = panel_size.width - window.y - 1;
        for (int column = 0; column < window.w; ++column) {
            const auto* source = pixels + (window.x + column) * panel_size.width + logical_x;
            copy_swapped_pixels(staging + column, source, window.h, window.w, -1);
        }
    } else {
        for (int row = 0; row < window.h; ++row) {
            const auto* source = pixels + (window.y + row) * panel_size.width + window.x;
            copy_swapped_pixels(staging + row * window.w, source, window.w, 1, 1);
        }
    }
}

}

class Co5300 {
public:
    esp_err_t init_io(const QspiConfig& bus, const Co5300Geometry& geometry)
    {
        const size_t pixels = geometry.band_pixels();
        ESP_RETURN_ON_ERROR(dma_bands_.allocate(pixels), TAG, "Allocate LCD DMA bands");
        return io_.init(bus, pixels * sizeof(uint16_t));
    }

    esp_err_t init_panel(std::span<const PanelInstruction> instructions) const
    {
        return io_.run(instructions);
    }

    [[gnu::always_inline]] esp_err_t present(const Co5300Geometry& geometry, std::span<PixelRect> windows,
                                           const uint16_t* pixels, const Canvas* canvas) const
    {
        ESP_RETURN_ON_FALSE(io_.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
        ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "Missing RGB565 frame");
        const auto panel_size = geometry.size;
        const auto damage = canvas ? canvas->damage_tile_rows() : std::span<const uint32_t>{};
        bool full = damage.empty();
        size_t count = 0;
        if (!full) {
            count = co5300::damage_windows(windows, damage, canvas->damage_tile_width(), geometry);
            if (count == 0) {
                return ESP_OK;
            }
            int area = 0;
            for (const auto window : windows.first(count)) {
                area += window.w * window.h;
            }
            full = area * 100 > panel_size.width * panel_size.height * 88;
        }
        if (full) {
            count = 0;
            for (int y = 0; y < panel_size.height; y += Co5300Geometry::band_height) {
                windows[count++] = {0, y, panel_size.width, std::min(Co5300Geometry::band_height, panel_size.height - y)};
            }
            ESP_RETURN_ON_ERROR(set_columns(geometry, 0, panel_size.width), TAG, "Set LCD columns");
            if (geometry.rotated_scan) {
                ESP_RETURN_ON_ERROR(set_rows(geometry, 0, panel_size.height), TAG, "Set LCD rows");
            }
        }
        int row_start = -1;
        int row_end = -1;
        for (size_t i = 0; i < count; ++i) {
            const auto window = windows[i];
            auto* staging = dma_bands_.band_for(i);
            co5300::copy_window(staging, pixels, window, geometry);
            if (!full) {
                ESP_RETURN_ON_ERROR(set_columns(geometry, window.x, window.x + window.w), TAG, "Set LCD columns");
            }
            if ((!full || !geometry.rotated_scan) && (row_start != window.y || row_end != window.y + window.h)) {
                row_start = window.y;
                row_end = window.y + window.h;
                ESP_RETURN_ON_ERROR(set_rows(geometry, row_start, row_end), TAG, "Set LCD rows");
            }
            const int command = full && geometry.rotated_scan && i != 0 ? LCD_CMD_RAMWRC : LCD_CMD_RAMWR;
            ESP_RETURN_ON_ERROR(io_.draw(command, staging, window.w * window.h), TAG, "Transfer LCD window");
        }
        return io_.drain();
    }

    esp_err_t set_brightness(uint8_t percent) const
    {
        ESP_RETURN_ON_FALSE(io_.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
        ESP_RETURN_ON_FALSE(percent <= 100, ESP_ERR_INVALID_ARG, TAG, "Brightness exceeds 100%%");
        const auto level = static_cast<uint8_t>(percent * 255 / 100);
        return io_.command(0x51, &level, sizeof(level));
    }

    esp_err_t set_display_on(bool on) const
    {
        ESP_RETURN_ON_FALSE(io_.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
        return io_.command(on ? LCD_CMD_DISPON : LCD_CMD_DISPOFF, nullptr, 0);
    }

private:
    esp_err_t set_address_range(bool rotated_scan, uint8_t command, int start, int end) const
    {
        const int last = end - 1;
        if (rotated_scan) {
            alignas(uint32_t) const uint8_t packet[]{0x02, 0x00, command, 0x00,
                static_cast<uint8_t>(start >> 8), static_cast<uint8_t>(start),
                static_cast<uint8_t>(last >> 8), static_cast<uint8_t>(last)};
            return io_.command_packet(packet, sizeof(packet));
        }
        const uint8_t bounds[]{static_cast<uint8_t>(start >> 8), static_cast<uint8_t>(start),
                               static_cast<uint8_t>(last >> 8), static_cast<uint8_t>(last)};
        return io_.command(command, bounds, sizeof(bounds));
    }

    esp_err_t set_columns(const Co5300Geometry& geometry, int start, int end) const
    {
        return set_address_range(geometry.rotated_scan, LCD_CMD_CASET,
                                 start + geometry.column_gap, end + geometry.column_gap);
    }

    esp_err_t set_rows(const Co5300Geometry& geometry, int start, int end) const
    {
        return set_address_range(geometry.rotated_scan, LCD_CMD_RASET, start, end);
    }

    static constexpr char TAG[] = "termtank-co5300";
    QspiPanelIo io_;
    DmaBands dma_bands_;
};

}
