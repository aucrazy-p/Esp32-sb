// SPDX-FileCopyrightText: 2025-2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include "driver/gpio.h"
#include "esp_check.h"

namespace tt {

inline esp_err_t init_feed_power_buttons(gpio_num_t feed, gpio_num_t power)
{
    constexpr char TAG[] = "termtank-buttons";
    gpio_config_t buttons{};
    buttons.pin_bit_mask = (1ULL << feed) | (1ULL << power);
    buttons.mode = GPIO_MODE_INPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&buttons), TAG, "Configure button inputs");
    return gpio_pullup_en(feed);
}

}
