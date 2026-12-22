// SPDX-FileCopyrightText: 2025-2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "components/display/dma_bands.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace tt::display {

struct QspiConfig {
    spi_host_device_t host;
    gpio_num_t cs;
    gpio_num_t clock;
    std::array<gpio_num_t, 4> data;
    int pclk_hz;
    unsigned spi_mode{};
    esp_intr_cpu_affinity_t affinity{ESP_INTR_CPU_AFFINITY_AUTO};
};

struct PanelInstruction {
    uint8_t command;
    uint8_t bytes;
    uint16_t delay_ms;
    uint8_t data[4];
};

class QspiPanelIo {
public:
    esp_err_t init(const QspiConfig& config, int max_transfer_bytes)
    {
        spi_bus_config_t bus{};
        bus.sclk_io_num = config.clock;
        bus.data0_io_num = config.data[0];
        bus.data1_io_num = config.data[1];
        bus.data2_io_num = config.data[2];
        bus.data3_io_num = config.data[3];
        bus.data4_io_num = GPIO_NUM_NC;
        bus.data5_io_num = GPIO_NUM_NC;
        bus.data6_io_num = GPIO_NUM_NC;
        bus.data7_io_num = GPIO_NUM_NC;
        bus.max_transfer_sz = max_transfer_bytes;
        bus.isr_cpu_id = config.affinity;
        ESP_RETURN_ON_ERROR(spi_bus_initialize(config.host, &bus, SPI_DMA_CH_AUTO), TAG, "Initialize LCD SPI bus");

        esp_lcd_panel_io_spi_config_t io{};
        io.cs_gpio_num = config.cs;
        io.dc_gpio_num = GPIO_NUM_NC;
        io.spi_mode = config.spi_mode;
        io.pclk_hz = config.pclk_hz;
        io.trans_queue_depth = 3;
        io.lcd_cmd_bits = 32;
        io.lcd_param_bits = 8;
        io.flags.quad_mode = true;
        return esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(config.host), &io, &io_);
    }

    bool ready() const { return io_ != nullptr; }

    esp_err_t run(std::span<const PanelInstruction> instructions) const
    {
        for (const auto& instruction : instructions) {
            ESP_RETURN_ON_ERROR(command(instruction.command, instruction.data, instruction.bytes), TAG,
                                "Initialize panel register 0x%02x", instruction.command);
            if (instruction.delay_ms != 0) {
                vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(instruction.delay_ms)));
            }
        }
        return ESP_OK;
    }

    esp_err_t command(uint8_t code, const void* data = nullptr, size_t size = 0) const
    {
        constexpr int write_register = 0x02 << 24;
        return esp_lcd_panel_io_tx_param(io_, write_register | (code << 8), data, size);
    }

    esp_err_t command_packet(const void* packet, size_t size) const
    {
        return esp_lcd_panel_io_tx_param(io_, -1, packet, size);
    }

    esp_err_t draw(int command, const uint16_t* data, size_t pixel_count) const
    {
        constexpr int write_pixels = 0x32 << 24;
        return esp_lcd_panel_io_tx_color(io_, write_pixels | (command << 8), data, pixel_count * sizeof(uint16_t));
    }

    esp_err_t drain() const { return drain_transfer(io_); }

private:
    static constexpr char TAG[] = "termtank-qspi";
    esp_lcd_panel_io_handle_t io_{};
};

}
