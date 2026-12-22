#pragma once

#include <optional>

#include "components/i2c_bus.h"
#include "core/battery.h"

namespace tt {

class Axp2101 {
public:
    void init(i2c_master_bus_handle_t bus)
    {
        if (bus && attach_i2c_device(bus, 0x34, 400'000, &device_) != ESP_OK) {
            device_ = nullptr;
        }
    }

    std::optional<BatteryStatus> read_battery() const
    {
        constexpr uint8_t status_register = 0x00;
        constexpr uint8_t percent_register = 0xA4;
        constexpr uint8_t battery_present = 1u << 3;
        uint8_t status[2];
        uint8_t percent;
        if (!device_ ||
            i2c_master_transmit_receive(device_, &status_register, 1, status, sizeof(status), 12) != ESP_OK ||
            !(status[0] & battery_present) ||
            i2c_master_transmit_receive(device_, &percent_register, 1, &percent, 1, 12) != ESP_OK ||
            percent > 100) {
            return std::nullopt;
        }
        // STATUS2 bits 7:5 report the battery current direction independently of VBUS.
        return BatteryStatus{percent, (status[1] >> 5) == 1};
    }

private:
    i2c_master_dev_handle_t device_{};
};

}
