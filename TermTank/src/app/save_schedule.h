#pragma once

#include <cstdint>

namespace tt {

class SaveSchedule {
public:
    void reset(int64_t now, uint32_t revision, bool legacy)
    {
        revision_ = revision;
        next_at_ = legacy ? now : now + save_interval_us;
        urgent_at_ = 0;
        retrying_ = false;
    }

    bool update(int64_t now, uint32_t revision, bool settings_changed)
    {
        if (settings_changed || revision != revision_) {
            revision_ = revision;
            urgent_at_ = now + save_delay_us;
        }
        return now >= next_at_ || (!retrying_ && urgent_at_ != 0 && now >= urgent_at_);
    }

    bool retrying() const { return retrying_; }

    void saved(int64_t now)
    {
        next_at_ = now + save_interval_us;
        urgent_at_ = 0;
        retrying_ = false;
    }

    void failed(int64_t now)
    {
        next_at_ = now + save_retry_us;
        urgent_at_ = 0;
        retrying_ = true;
    }

private:
    static constexpr int64_t save_delay_us = 2'000'000;
    static constexpr int64_t save_retry_us = 30'000'000;
    static constexpr int64_t save_interval_us = 15 * 60 * 1'000'000;

    int64_t next_at_{};
    int64_t urgent_at_{};
    uint32_t revision_{};
    bool retrying_{};
};

}
