#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "driver/i2c_master.h"
#include "esp_timer.h"

namespace tt {

class Qmi8658 {
    static constexpr size_t sample_bytes = 6;

public:
    struct AccelerationBatch {
        std::array<uint8_t, 32 * sample_bytes> data;
        size_t count{};
        int64_t newest_at{};
        bool discontinuity{};
        bool latest_only{};

        std::array<float, 3> at(size_t index) const
        {
            const auto* sample = data.data() + index * sample_bytes;
            std::array<float, 3> result;
            for (size_t axis = 0; axis < result.size(); ++axis) {
                const auto raw = static_cast<int16_t>(sample[axis * 2] | sample[axis * 2 + 1] << 8);
                result[axis] = raw / 4096.0f;
            }
            return result;
        }

        int64_t time_at(size_t index) const
        {
            constexpr int64_t sample_period_us = 4'000;
            return newest_at - static_cast<int64_t>(count - 1 - index) * sample_period_us;
        }
    };

    bool available() const { return device_ != nullptr; }

    // Read the current acceleration in g directly from the data registers
    // (bypass/FIFO mode independent). Used for scene tilt on LCD-1.54.
    bool read_acceleration_now(float& x, float& y, float& z)
    {
        if (!device_) {
            return false;
        }
        constexpr uint8_t ax_l = 0x35;
        uint8_t raw[6];
        if (read(ax_l, raw, sizeof(raw)) != ESP_OK) {
            return false;
        }
        const auto axis = [&](int index) {
            const auto value = static_cast<int16_t>(raw[index * 2] | raw[index * 2 + 1] << 8);
            return value / 4096.0f;
        };
        x = axis(0);
        y = axis(1);
        z = axis(2);
        return true;
    }

    void init(i2c_master_bus_handle_t bus)
    {
        constexpr uint8_t address = 0x6B;
        if (!bus || i2c_master_probe(bus, address, timeout_ms) != ESP_OK) {
            return;
        }

        i2c_device_config_t config{};
        config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        config.device_address = address;
        config.scl_speed_hz = 400'000;
        if (i2c_master_bus_add_device(bus, &config, &device_) != ESP_OK) {
            return;
        }

        constexpr uint8_t who_am_i = 0x00;
        constexpr uint8_t ctrl1 = 0x02;
        constexpr uint8_t ctrl2 = 0x03;
        constexpr uint8_t ctrl7 = 0x08;
        constexpr uint8_t accelerometer_off = 0;
        constexpr uint8_t little_endian_auto_increment = 0x40;
        constexpr uint8_t range_8g_at_250_hz = 0x25;
        constexpr uint8_t accelerometer_only = 0x01;
        uint8_t identity = 0;
        if (read(who_am_i, &identity, 1) != ESP_OK || identity != 0x05 ||
            write(ctrl7, accelerometer_off) != ESP_OK || write(ctrl1, little_endian_auto_increment) != ESP_OK ||
            write(ctrl2, range_8g_at_250_hz) != ESP_OK || write(fifo_ctrl, fifo_bypass_32) != ESP_OK ||
            write(ctrl7, accelerometer_only) != ESP_OK) {
            disable();
        }
    }

    bool read_acceleration(bool visible, bool recording, AccelerationBatch& batch)
    {
        if (!visible || !recording) {
            fifo_primed_ = false;
        }
        const bool use_fifo = recording && fifo_available_;
        if (!device_ || !visible || (!use_fifo && !fifo_running_)) {
            return false;
        }
        const int64_t now_us = esp_timer_get_time();
        if (now_us < next_sample_us_) {
            return false;
        }
        next_sample_us_ = now_us + 40'000;

        if (use_fifo != fifo_running_) {
            if (write(fifo_ctrl, use_fifo ? fifo_stream_32 : fifo_bypass_32, fifo_control_timeout_ms) != ESP_OK) {
                if (++mode_failures_ == 3) {
                    disable();
                }
                return false;
            }
            mode_failures_ = 0;
            fifo_running_ = use_fifo;
            fifo_primed_ = use_fifo;
            batch.discontinuity = true;
            return true;
        }

        if (!read_fifo(batch)) {
            fifo_primed_ = false;
            if (++fifo_failures_ == 3) {
                fifo_available_ = false;
            }
            return false;
        }
        fifo_failures_ = 0;
        if (batch.count == 0) {
            return false;
        }
        batch.newest_at = now_us;
        if (!fifo_primed_) {
            fifo_primed_ = true;
            batch.discontinuity = true;
            batch.latest_only = true;
        }
        return true;
    }

private:
    static constexpr int timeout_ms = 10;
    static constexpr int fifo_control_timeout_ms = 3;
    static constexpr int fifo_burst_timeout_ms = 7;
    static constexpr int64_t ctrl9_wait_us = 1'500;
    static constexpr uint8_t ctrl9 = 0x0A;
    static constexpr uint8_t ctrl9_ack = 0x00;
    static constexpr uint8_t ctrl9_request_fifo = 0x05;
    static constexpr uint8_t fifo_ctrl = 0x14;
    static constexpr uint8_t fifo_count = 0x15;
    static constexpr uint8_t fifo_data = 0x17;
    static constexpr uint8_t fifo_bypass_32 = 0x04;
    static constexpr uint8_t fifo_stream_32 = 0x06;
    static constexpr uint8_t status_int = 0x2D;
    static constexpr uint8_t ctrl9_done = 0x80;
    static constexpr uint8_t legacy_ctrl9_done = 0x01;
    enum class Ctrl9Completion : uint8_t { Failed, ReadCleared, Acknowledged };

    bool acknowledge_ctrl9()
    {
        if (write(ctrl9, ctrl9_ack, fifo_control_timeout_ms) != ESP_OK) {
            return false;
        }
        const auto deadline = esp_timer_get_time() + ctrl9_wait_us;
        uint8_t status;
        do {
            if (read(status_int, &status, 1, fifo_control_timeout_ms) != ESP_OK) {
                return false;
            }
            if ((status & ctrl9_done) == 0) {
                return true;
            }
        } while (esp_timer_get_time() < deadline);
        return false;
    }

    Ctrl9Completion request_fifo()
    {
        if (write(ctrl9, ctrl9_request_fifo, fifo_control_timeout_ms) != ESP_OK) {
            return Ctrl9Completion::Failed;
        }
        const auto deadline = esp_timer_get_time() + ctrl9_wait_us;
        // Early QMI8658C revisions clear CmdDone on STATUS1 read. Rev A uses STATUSINT and an explicit acknowledgement.
        uint8_t status[3];
        do {
            if (read(status_int, status, sizeof(status), fifo_control_timeout_ms) != ESP_OK) {
                return Ctrl9Completion::Failed;
            }
            if (status[0] & ctrl9_done) {
                return acknowledge_ctrl9() ? Ctrl9Completion::Acknowledged : Ctrl9Completion::Failed;
            }
            if (status[2] & legacy_ctrl9_done) {
                return Ctrl9Completion::ReadCleared;
            }
        } while (esp_timer_get_time() < deadline);
        return Ctrl9Completion::Failed;
    }

    bool read_fifo(AccelerationBatch& burst)
    {
        uint8_t status[2];
        if (read(fifo_count, status, sizeof(status), fifo_control_timeout_ms) != ESP_OK) {
            return false;
        }
        const size_t count = status[0] | ((status[1] & 0x03) << 8);
        if (count == 0) {
            return true;
        }
        const auto completion = request_fifo();
        if (completion == Ctrl9Completion::Failed) {
            write(ctrl9, ctrl9_ack, fifo_control_timeout_ms);
            write(fifo_ctrl, fifo_stream_32, fifo_control_timeout_ms);
            return false;
        }

        constexpr uint8_t fifo_full = 0x80;
        constexpr uint8_t fifo_overflow = 0x20;
        // Earlier QMI8658C documentation reports byte counts. A full FIFO identifies the unit on either revision.
        if (status[1] & fifo_full) {
            if (count == burst.data.size()) {
                fifo_count_scale_ = 1;
            } else if (count * 2 == burst.data.size()) {
                fifo_count_scale_ = 2;
            }
        }
        const size_t documented_scale = completion == Ctrl9Completion::Acknowledged ? 2 : 1;
        const size_t scale = fifo_count_scale_ != 0 ? fifo_count_scale_ : documented_scale;
        burst.count = count * scale / sample_bytes;
        burst.discontinuity = (status[1] & fifo_overflow) != 0;
        const size_t bytes = burst.count * sample_bytes;
        const bool drained = bytes <= burst.data.size() &&
                             (bytes == 0 || read(fifo_data, burst.data.data(), bytes, fifo_burst_timeout_ms) == ESP_OK);
        const bool resumed = write(fifo_ctrl, fifo_stream_32, fifo_control_timeout_ms) == ESP_OK;
        return drained && resumed;
    }

    esp_err_t read(uint8_t reg, uint8_t* data, size_t size, int timeout = timeout_ms) const
    {
        return i2c_master_transmit_receive(device_, &reg, 1, data, size, timeout);
    }

    esp_err_t write(uint8_t reg, uint8_t value, int timeout = timeout_ms) const
    {
        const uint8_t data[]{reg, value};
        return i2c_master_transmit(device_, data, sizeof(data), timeout);
    }

    void disable()
    {
        i2c_master_bus_rm_device(device_);
        device_ = nullptr;
    }

    i2c_master_dev_handle_t device_{};
    int64_t next_sample_us_{};
    uint8_t fifo_count_scale_{};
    uint8_t fifo_failures_{};
    uint8_t mode_failures_{};
    bool fifo_available_{true};
    bool fifo_running_{};
    bool fifo_primed_{};
};

}
