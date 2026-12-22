// SPDX-FileCopyrightText: 2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#pragma once

#include <cstdint>

#include "bsp/board_hal.h"
#include "components/i2c_bus.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

namespace tt::touch {

class Axs15231b {
public:
    esp_err_t init(i2c_master_bus_handle_t bus)
    {
        return attach_i2c_device(bus, 0x3B, 300'000, &io_);
    }

    TouchSample read()
    {
        constexpr uint8_t request[]{0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00};
        uint8_t sample[32]{};
        const auto result = io_ ? i2c_master_transmit_receive(io_, request, sizeof(request), sample, sizeof(sample),
                                                              timeout_ms)
                                : ESP_ERR_INVALID_STATE;
        if (result != ESP_OK) {
            if (io_ && !wait_for_release_) {
                ESP_LOGW(TAG, "AXS15231B touch read failed: %s", esp_err_to_name(result));
            }
            wait_for_release_ = true;
            return {false, 0, 0, false, true};
        }
        const auto points = sample[1];
        if (points == 0 || points >= 5) {
            if (points != 0 && !logged_empty_report_) {
                ESP_LOGI(TAG, "AXS15231B empty touch report (points=%u)", static_cast<unsigned>(points));
                logged_empty_report_ = true;
            }
            wait_for_release_ = false;
            return {};
        }
        if (wait_for_release_) {
            return {false, 0, 0, false, true};
        }
        return {true, ((sample[2] & 0x0F) << 8) | sample[3], ((sample[4] & 0x0F) << 8) | sample[5]};
    }

private:
    static constexpr char TAG[] = "termtank-axs15231b-touch";
    static constexpr int timeout_ms = 12;
    i2c_master_dev_handle_t io_{};
    bool wait_for_release_{};
    bool logged_empty_report_{};
};

}
