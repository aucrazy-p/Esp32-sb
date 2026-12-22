#pragma once

#include <algorithm>
#include <cmath>

#include "motion_tap.h"
#include "components/motion/qmi8658/qmi8658.h"

namespace tt {

class PrismMotion {
public:
    void init(i2c_master_bus_handle_t bus) { sensor_.init(bus); }
    bool available() const { return sensor_.available(); }

    // Steering tilt in [-1, 1] for the holographic Christmas tree, matching
    // holo-christmas-tree's Motion.h (gravity X with a small dead zone).
    float read_tilt()
    {
        float x, y, z;
        if (!sensor_.read_acceleration_now(x, y, z)) {
            return 0.f;
        }
        // Screen rotation 0 uses +accelerometer X for right-down tilt.
        gravity_x_ += (-x - gravity_x_) * 0.12f;
        const float steer = std::clamp((std::fabs(gravity_x_) - 0.045f) / 0.955f, 0.f, 1.f);
        return std::copysign(steer, gravity_x_);
    }

    bool read_tap(const BoardHardware& hardware, bool visible, bool prism)
    {
        Qmi8658::AccelerationBatch batch;
        if (!sensor_.read_acceleration(visible, prism, batch)) {
            return false;
        }
        if (batch.discontinuity) {
            detector_.reset_sample();
        }
        if (batch.latest_only) {
            detector_.sample(hardware, batch.at(batch.count - 1), batch.newest_at);
            return false;
        }
        bool tapped = false;
        for (size_t i = 0; i < batch.count; ++i) {
            tapped |= detector_.sample(hardware, batch.at(i), batch.time_at(i));
        }
        return tapped;
    }

private:
    Qmi8658 sensor_;
    TopTapDetector detector_;
    float gravity_x_{};
};

}
