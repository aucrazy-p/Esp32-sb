// SPDX-FileCopyrightText: 2025 Waveshare
// SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "bsp/board_hal.h"
#include "components/i2c_bus.h"
#include "components/power/reset_gpio.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace tt::touch {

class Cst92xx {
public:
    esp_err_t init(i2c_master_bus_handle_t bus, gpio_num_t interrupt, gpio_num_t reset)
    {
        ESP_RETURN_ON_ERROR(attach_i2c_device(bus, 0x5A, 400'000, &io_), TAG, "Attach CST92xx touch controller");
        ESP_RETURN_ON_ERROR(gpio_set_direction(interrupt, GPIO_MODE_INPUT), TAG, "Configure touch interrupt");
        ESP_RETURN_ON_ERROR(reset_active_low(reset, 50), TAG, "Reset touch controller");

        constexpr uint8_t command_mode[]{0xD1, 0x01};
        ESP_RETURN_ON_ERROR(i2c_master_transmit(io_, command_mode, sizeof(command_mode), timeout_ms),
                            TAG, "Select CST92xx command register");
        wait_ms(2);
        ESP_RETURN_ON_ERROR(i2c_master_transmit(io_, command_mode, sizeof(command_mode), timeout_ms),
                            TAG, "Enter CST92xx command mode");
        wait_ms(10);

        uint8_t identity[4]{};
        ESP_RETURN_ON_ERROR(read_register(0xD1FC, identity, sizeof(identity)), TAG, "Read CST92xx checkcode");
        ESP_RETURN_ON_ERROR(read_register(0xD1F8, identity, sizeof(identity)), TAG, "Read CST92xx resolution");
        ESP_LOGI(TAG, "Touch reports %d x %d", identity[0] | identity[1] << 8, identity[2] | identity[3] << 8);
        ESP_RETURN_ON_ERROR(read_register(0xD204, identity, sizeof(identity)), TAG, "Read CST92xx project ID");
        schedule_sample();
        ready_ = true;
        return ESP_OK;
    }

    TouchSample read()
    {
        if (!ready_) {
            return {};
        }
        if (esp_timer_get_time() < sample_ready_at_) {
            return last_;
        }
        uint8_t sample[10]{};
        const auto status = sample_ready_at_ != 0
            ? i2c_master_receive(io_, sample, sizeof(sample), timeout_ms) : ESP_ERR_INVALID_STATE;
        schedule_sample();
        if (status != ESP_OK) {
            last_ = {false, 0, 0, false, true};
        } else if (sample[6] != 0xAB || (sample[5] & 0x7F) == 0 || (sample[0] & 0x0F) != 0x06) {
            last_ = {};
        } else {
            last_ = {true, (sample[1] << 4) | (sample[3] >> 4), (sample[2] << 4) | (sample[3] & 0x0F)};
        }
        return last_;
    }

private:
    static void wait_ms(unsigned milliseconds)
    {
        vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(milliseconds)));
    }

    esp_err_t select_register(uint16_t address) const
    {
        const uint8_t selection[]{static_cast<uint8_t>(address >> 8), static_cast<uint8_t>(address)};
        return i2c_master_transmit(io_, selection, sizeof(selection), timeout_ms);
    }

    esp_err_t read_register(uint16_t address, uint8_t* data, size_t size) const
    {
        ESP_RETURN_ON_ERROR(select_register(address), TAG, "Select touch register");
        // The Waveshare CST92xx driver issues a STOP and waits before reading a selected register.
        wait_ms(register_settle_us / 1000);
        return i2c_master_receive(io_, data, size, timeout_ms);
    }

    void schedule_sample()
    {
        sample_ready_at_ = select_register(0xD000) == ESP_OK
            ? esp_timer_get_time() + register_settle_us : 0;
    }

    static constexpr char TAG[] = "termtank-cst92xx";
    static constexpr int timeout_ms = 12;
    static constexpr int64_t register_settle_us = 2'000;
    i2c_master_dev_handle_t io_{};
    int64_t sample_ready_at_{};
    TouchSample last_{};
    bool ready_{};
};

}
