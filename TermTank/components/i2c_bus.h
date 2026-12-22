// SPDX-FileCopyrightText: 2025-2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstdint>

#include "driver/gpio.h"
#include "driver/i2c_master.h"

namespace tt {

inline esp_err_t init_i2c_bus(i2c_port_num_t port, gpio_num_t clock, gpio_num_t data,
                              bool internal_pullup, i2c_master_bus_handle_t* bus)
{
    i2c_master_bus_config_t config{};
    config.i2c_port = port;
    config.scl_io_num = clock;
    config.sda_io_num = data;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = internal_pullup;
    return i2c_new_master_bus(&config, bus);
}

inline esp_err_t attach_i2c_device(i2c_master_bus_handle_t bus, uint8_t address, uint32_t frequency,
                                   i2c_master_dev_handle_t* device)
{
    i2c_device_config_t config{};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = address;
    config.scl_speed_hz = frequency;
    return i2c_master_bus_add_device(bus, &config, device);
}

}
