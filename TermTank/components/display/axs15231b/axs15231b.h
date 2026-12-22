// SPDX-FileCopyrightText: 2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "bsp/board_hal.h"
#include "components/display/qspi_panel_io.h"
#include "esp_check.h"
#include "esp_lcd_panel_commands.h"

namespace tt::display {

class Axs15231b {
public:
    esp_err_t init_io(const QspiConfig& bus, int native_width, int band_rows)
    {
        const int band_pixels = native_width * band_rows;
        ESP_RETURN_ON_ERROR(dma_bands_.allocate(band_pixels), TAG, "Allocate LCD DMA bands");
        return io_.init(bus, band_pixels * sizeof(uint16_t));
    }

    esp_err_t init_panel(std::span<const PanelInstruction> instructions) const
    {
        return io_.run(instructions);
    }

    bool ready() const { return io_.ready(); }

    esp_err_t present(const uint16_t* pixels, BoardDimensions native_panel, int band_rows) const
    {
        ESP_RETURN_ON_FALSE(io_.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
        ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "Missing RGB565 frame");
        const int band_pixels = native_panel.width * band_rows;
        const int last_column = native_panel.width - 1;
        const uint8_t columns[]{0x00, 0x00, static_cast<uint8_t>(last_column >> 8),
                                static_cast<uint8_t>(last_column)};

        for (int offset = 0; offset < native_panel.height; offset += band_rows) {
            auto* staging = dma_bands_.band_for(offset / band_rows);
            for (int row = 0; row < band_rows; ++row) {
                const auto* source = pixels + last_column * native_panel.height + offset + row;
                copy_swapped_pixels(staging + row * native_panel.width, source, native_panel.width, 1,
                                    -native_panel.height);
            }

            // QSPI on the AXS15231B advances its address after each band and uses the continuation command.
            ESP_RETURN_ON_ERROR(io_.command(LCD_CMD_CASET, columns, sizeof(columns)), TAG, "Set LCD columns");
            const int write = offset == 0 ? LCD_CMD_RAMWR : LCD_CMD_RAMWRC;
            ESP_RETURN_ON_ERROR(io_.draw(write, staging, band_pixels), TAG, "Transfer LCD band");
        }
        return io_.drain();
    }

private:
    static constexpr char TAG[] = "termtank-axs15231b-display";
    QspiPanelIo io_;
    DmaBands dma_bands_;
};

}
