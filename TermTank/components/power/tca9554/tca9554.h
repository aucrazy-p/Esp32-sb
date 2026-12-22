// SPDX-FileCopyrightText: 2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstdint>

#include "components/i2c_bus.h"
#include "driver/i2c_master.h"

namespace tt {

class Tca9554 {
public:
    esp_err_t init(i2c_master_bus_handle_t bus, uint8_t address)
    {
        return attach_i2c_device(bus, address, 400'000, &io_);
    }

    esp_err_t read_output(uint8_t* value) const { return read(output, value); }
    esp_err_t read_direction(uint8_t* value) const { return read(direction, value); }
    esp_err_t write_direction(uint8_t value) const { return write(direction, value); }

    esp_err_t set_levels(uint8_t value)
    {
        const auto status = write(output, value);
        if (status == ESP_OK) {
            levels_ = value;
        }
        return status;
    }

    uint8_t levels() const { return levels_; }

private:
    esp_err_t read(uint8_t reg, uint8_t* value) const
    {
        return i2c_master_transmit_receive(io_, &reg, 1, value, 1, timeout_ms);
    }

    esp_err_t write(uint8_t reg, uint8_t value) const
    {
        const uint8_t data[]{reg, value};
        return i2c_master_transmit(io_, data, sizeof(data), timeout_ms);
    }

    static constexpr uint8_t output = 0x01;
    static constexpr uint8_t direction = 0x03;
    static constexpr int timeout_ms = 12;
    i2c_master_dev_handle_t io_{};
    uint8_t levels_{};
};

}
