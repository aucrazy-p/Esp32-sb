#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "board_description.h"

namespace tt {

using Acceleration = std::array<float, 3>;

class TopTapDetector {
public:
    bool sample(const BoardHardware& hardware, Acceleration acceleration, int64_t now_us)
    {
        const auto previous = previous_;
        previous_ = acceleration;
        if (!has_sample_) {
            has_sample_ = true;
            return false;
        }

        if (now_us < ready_at_) {
            return false;
        }

        constexpr float epsilon_g = 0.04f;
        const float dz = std::abs(acceleration[2] - previous[2]);
        const float lateral = std::abs(acceleration[0] - previous[0]) +
                              std::abs(acceleration[1] - previous[1]);
        if (dz <= hardware.imu_tap_z_delta_g || dz <= hardware.imu_tap_z_ratio * (lateral + epsilon_g)) {
            return false;
        }

        ready_at_ = now_us + 300'000;
        return true;
    }

    void reset_sample()
    {
        has_sample_ = false;
    }

private:
    Acceleration previous_{};
    int64_t ready_at_{};
    bool has_sample_{};
};

}
