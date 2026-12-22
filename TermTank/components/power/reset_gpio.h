// SPDX-FileCopyrightText: 2025-2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <algorithm>

#include "driver/gpio.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace tt {

inline esp_err_t reset_active_low(gpio_num_t pin, unsigned settle_ms)
{
    constexpr char TAG[] = "termtank-reset";
    ESP_RETURN_ON_ERROR(gpio_set_direction(pin, GPIO_MODE_OUTPUT), TAG, "Configure reset pin");
    ESP_RETURN_ON_ERROR(gpio_set_level(pin, 0), TAG, "Assert reset");
    vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(10)));
    ESP_RETURN_ON_ERROR(gpio_set_level(pin, 1), TAG, "Release reset");
    vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(settle_ms)));
    return ESP_OK;
}

}
