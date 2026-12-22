// SPDX-FileCopyrightText: 2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstdint>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_check.h"

namespace tt::display {

struct PwmBacklight {
    gpio_num_t pin;
    ledc_mode_t speed;
    ledc_timer_t timer;
    ledc_channel_t channel;
    ledc_timer_bit_t resolution;
    uint32_t frequency;
    ledc_clk_cfg_t clock;

    esp_err_t init() const
    {
        ledc_timer_config_t timer_config{};
        timer_config.speed_mode = speed;
        timer_config.duty_resolution = resolution;
        timer_config.timer_num = timer;
        timer_config.freq_hz = frequency;
        timer_config.clk_cfg = clock;
        ESP_RETURN_ON_ERROR(ledc_timer_config(&timer_config), TAG, "Configure backlight PWM timer");

        ledc_channel_config_t channel_config{};
        channel_config.gpio_num = pin;
        channel_config.speed_mode = speed;
        channel_config.channel = channel;
        channel_config.timer_sel = timer;
        return ledc_channel_config(&channel_config);
    }

    esp_err_t set_duty(uint32_t duty) const
    {
        ESP_RETURN_ON_ERROR(ledc_set_duty(speed, channel, duty), TAG, "Set backlight PWM duty");
        return resume();
    }

    esp_err_t resume() const { return ledc_update_duty(speed, channel); }
    esp_err_t stop(unsigned idle_level) const { return ledc_stop(speed, channel, idle_level); }

private:
    static constexpr char TAG[] = "termtank-backlight";
};

}
