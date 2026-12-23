#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

#include "bsp/board_hal.h"
#include "ui/buttons.h"

namespace tt {

class ButtonSampler {
public:
    struct Reading {
        ButtonSample levels{};
        int64_t at{};
    };

    struct Batch {
        std::array<Reading, 32> changes{};
        size_t count{};
        bool interrupted{};
        Reading latest{};
    };

    esp_err_t start(BoardHal& board)
    {
        board_ = &board;
        record();
        const esp_timer_create_args_t config{
            .callback = [](void* arg) { static_cast<ButtonSampler*>(arg)->record(); },
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "buttons",
            .skip_unhandled_events = true,
        };
        esp_timer_handle_t timer{};
        const auto result = esp_timer_create(&config, &timer);
        if (result != ESP_OK) {
            return result;
        }
        return esp_timer_start_periodic(timer, 5'000);
    }

    const Batch& take()
    {
        portENTER_CRITICAL(&lock_);
        const unsigned ready = active_;
        batches_[ready].latest = latest_;
        active_ ^= 1;
        batches_[active_].count = 0;
        batches_[active_].interrupted = false;
        portEXIT_CRITICAL(&lock_);
        return batches_[ready];
    }

private:
    static bool changed(bool level, bool previous, int64_t at, int64_t& confirm_at)
    {
        if (level != previous) {
            confirm_at = at + Buttons::kDebounceUs;
            return true;
        }
        if (confirm_at && at >= confirm_at) {
            confirm_at = 0;
            return true;
        }
        return false;
    }

    void record()
    {
        const Reading reading{board_->read_buttons(), esp_timer_get_time()};
        portENTER_CRITICAL(&lock_);
        auto& batch = batches_[active_];
        const bool feed = changed(reading.levels.feed, latest_.levels.feed, reading.at, feed_confirm_at_);
        const bool power = changed(reading.levels.power, latest_.levels.power, reading.at, power_confirm_at_);
        const bool key = changed(reading.levels.key, latest_.levels.key, reading.at, key_confirm_at_);
        latest_ = reading;
        if ((feed || power || key) && !batch.interrupted) {
            if (batch.count == batch.changes.size()) {
                batch.count = 0;
                batch.interrupted = true;
            } else {
                batch.changes[batch.count++] = reading;
            }
        }
        portEXIT_CRITICAL(&lock_);
    }

    BoardHal* board_{};
    portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
    std::array<Batch, 2> batches_{};
    unsigned active_{};
    Reading latest_{};
    int64_t feed_confirm_at_{};
    int64_t power_confirm_at_{};
    int64_t key_confirm_at_{};
};

}
