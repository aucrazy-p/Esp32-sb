#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ctime>

#include "bsp/board_hal.h"
#include "render/aquarium.h"
#include "ui/touch_menu.h"

namespace tt {

inline constexpr int64_t kMultiTapUs = 260'000;
inline constexpr int64_t kLongPressUs = 500'000;
inline constexpr int64_t kHoldProgressUs = 140'000;

class AquariumClock {
public:
    AquariumClock(unsigned minutes, int64_t now) : anchor_(now), manual_minutes_(minutes) {}

    void adjust(unsigned minutes, int64_t now, int offset_minutes)
    {
        manual_day_ = local_day(now, utc(), offset_minutes);
        manual_minutes_ = minutes;
        anchor_ = now;
        use_utc_ = false;
        manual_known_ = true;
    }

    void network_update(bool synchronized)
    {
        if (synchronized && !network_synced_) {
            utc_known_ = true;
            use_utc_ = true;
        }
        network_synced_ = synchronized;
    }

    bool known() const { return use_utc_ ? utc() != 0 : manual_known_; }

    std::optional<unsigned> known_minutes(int64_t now, int offset_minutes) const
    {
        return known() ? std::optional{local_minutes(now, offset_minutes)} : std::nullopt;
    }

    Daypart daypart(unsigned minutes) const
    {
        constexpr unsigned day_start = 7 * 60;
        constexpr unsigned dusk_start = 17 * 60 + 30;
        constexpr unsigned evening_start = 19 * 60;
        constexpr unsigned night_start = 23 * 60;
        constexpr Daypart evening = Daypart::Day;
        if (!known()) {
            return Daypart::Day;
        }
        if (minutes < day_start || minutes >= night_start) {
            return Daypart::Night;
        }
        if (minutes >= evening_start) {
            return evening;
        }
        return minutes >= dusk_start ? Daypart::Dusk : Daypart::Day;
    }

    uint64_t utc() const
    {
        const auto seconds = utc_known_ ? static_cast<uint64_t>(std::time(nullptr)) : 0;
        return valid_wall_clock(seconds) ? seconds : 0;
    }

    unsigned local_minutes(int64_t now, int offset_minutes) const
    {
        if (use_utc_) {
            const int utc_minute = static_cast<int>(utc() / 60 % kMinutesPerDay);
            return static_cast<unsigned>((utc_minute + offset_minutes + kMinutesPerDay) % kMinutesPerDay);
        }
        return manual_total_minutes(now) % kMinutesPerDay;
    }

    const std::optional<ClockDate>& local_date(int64_t now, uint64_t utc_seconds, int offset_minutes)
    {
        const uint32_t day = local_day(now, utc_seconds, offset_minutes);
        if (day == 0) {
            date_.reset();
        } else if (!date_ || date_->local_day != day) {
            const auto midnight = static_cast<std::time_t>(day) * 86400;
            std::tm date{};
            if (gmtime_r(&midnight, &date)) {
                date_ = ClockDate{day, date.tm_mon + 1, date.tm_mday, date.tm_wday};
            } else {
                date_.reset();
            }
        }
        return date_;
    }

private:
    static constexpr int kMinutesPerDay = 24 * 60;

    int64_t manual_total_minutes(int64_t now) const
    {
        return manual_minutes_ + (now - anchor_) / 60'000'000;
    }

    uint32_t local_day(int64_t now, uint64_t utc_seconds, int offset_minutes) const
    {
        if (use_utc_) {
            const auto local_seconds = static_cast<std::time_t>(utc_seconds) + offset_minutes * 60;
            return local_seconds >= 86400 ? static_cast<uint32_t>(local_seconds / 86400) : 0;
        }
        return manual_day_ != 0 ? manual_day_ + manual_total_minutes(now) / kMinutesPerDay : 0;
    }

    std::optional<ClockDate> date_;
    int64_t anchor_{};
    unsigned manual_minutes_{};
    uint32_t manual_day_{};
    bool network_synced_{};
    bool utc_known_{};
    bool manual_known_{};
    bool use_utc_{};
};

class Gestures {
public:
    void poll(const TouchSample& sample, int64_t now, const BoardProfile& board, int w, int h,
              Ecosystem& ecosystem, TouchMenu& menu, Settings& settings, unsigned local_minutes,
              NetworkClock& network, bool clock_needs_sync = false)
    {
        if (settings.prism_enabled && !menu.visible()) {
            held_ = false;
            tap_time_.reset();
            dragging_ = consumed_ = false;
            return;
        }
        if (sample.cancelled) {
            held_ = false;
            tap_time_.reset();
            menu.cancel_press();
            return;
        }

        const Pixels p{sample.x, sample.y};
        if (sample.pressed) {
            if (!held_) {
                const bool bottom = in_hotzone(p, board, w, h, settings);
                const bool hold_allowed = !menu.visible() && !bottom;
                begin(p, now, bottom, hold_allowed);
            }
            update_press(p, now, board, w, h, ecosystem, menu, settings);
            held_ = true;
            return;
        }

        if (!held_) {
            return;
        }
        held_ = false;
        update_press(sample.release_position ? p : last_, now, board, w, h, ecosystem, menu, settings);
        if (!consumed_) {
            release(now, board, w, h, ecosystem, menu, settings, local_minutes, network, clock_needs_sync);
        }
    }

    AquariumInteraction interaction(int64_t now, float elapsed_seconds, bool menu_open = false)
    {
        const bool active = !menu_open && last_input_ && now - *last_input_ < 3'000'000;
        const float change = elapsed_seconds * (active ? 8.f : -2.5f);
        hud_opacity_ = menu_open ? 0.f : std::clamp(hud_opacity_ + change, 0.f, 1.f);
        const auto press_age = now - press_time_;
        std::optional<HoldProgress> progress;
        if (held_ && hold_allowed_ && !dragging_ && !consumed_ && press_age >= kHoldProgressUs) {
            progress = HoldProgress{last_, static_cast<float>(press_age - kHoldProgressUs) /
                                          (kLongPressUs - kHoldProgressUs)};
        }
        const auto trail = std::span(trail_).first(trail_size_);
        const auto first_live = std::find_if(trail.begin(), trail.end(), [now](const auto& segment) {
            return now - segment.time < kSlashLifeUs;
        });
        return {now, hud_opacity_, trail.subspan(first_live - trail.begin()), progress, menu_open};
    }

    void cancel_pending_tap() { tap_time_.reset(); }

    void reset()
    {
        *this = {};
    }

private:
    static Vec map(Pixels location, const BoardProfile& board, int w, int h, const Settings& settings)
    {
        const auto r = aquarium_viewport(board, w, h, settings);
        int x = location.x;
        if (settings.prism_enabled && board.scene.prism_square_crop && (x < r.x || x >= r.x + r.w)) {
            const int quarter = r.w / 4;
            x = x < r.x ? r.x + std::clamp(x, 0, r.x - 1) * quarter / std::max(1, r.x)
                        : r.x + r.w - quarter +
                              (x - r.x - r.w) * quarter / std::max(1, w - r.x - r.w);
        }
        x = std::clamp(x, r.x, r.x + r.w - 1);
        int y = std::clamp(location.y, r.y, r.y + r.h - 1);
        if (settings.prism_enabled && settings.prism_mirror_h) {
            x = 2 * r.x + r.w - 1 - x;
        }
        if (settings.prism_enabled && settings.prism_mirror_v) {
            y = 2 * r.y + r.h - 1 - y;
        }
        return {static_cast<float>(x), static_cast<float>(y)};
    }

    static bool in_hotzone(Pixels p, const BoardProfile& board, int w, int h, const Settings& settings)
    {
        if (settings.prism_enabled || !aquarium_menu_hotzone(board, w, h).contains(p.x, p.y)) {
            return false;
        }
        const int x = p.x - w / 2;
        const int y = p.y - h / 2;
        const int radius = std::min(w, h) / 2;
        return board.hardware.shape != SCREEN_SHAPE_ROUND || x * x + y * y <= radius * radius;
    }

    void begin(Pixels p, int64_t now, bool bottom, bool hold_allowed)
    {
        start_ = last_ = p;
        press_time_ = now;
        last_input_ = now;
        bottom_ = bottom;
        hold_allowed_ = hold_allowed;
        dragging_ = consumed_ = false;
    }

    void open_menu(TouchMenu& menu)
    {
        menu.open();
        tap_time_.reset();
        consumed_ = true;
    }

    void update_press(Pixels p, int64_t now, const BoardProfile& board, int w, int h,
                      Ecosystem& ecosystem, TouchMenu& menu, const Settings& settings)
    {
        last_input_ = now;
        if (consumed_) {
            return;
        }
        if (menu.visible()) {
            menu.press(p);
            last_ = p;
            return;
        }

        const int dx = p.x - start_.x;
        const int dy = start_.y - p.y;
        constexpr int drag_distance = 12;
        const bool moved = dx * dx + dy * dy > drag_distance * drag_distance;
        if ((bottom_ && dy >= 24 && dy >= std::abs(dx)) ||
            (hold_allowed_ && !dragging_ && !moved && now - press_time_ >= kLongPressUs)) {
            open_menu(menu);
            return;
        }

        if (bottom_ && !dragging_ && dy > 0 && dy >= std::abs(dx)) {
            last_ = p;
            return;
        }
        if ((moved || dragging_) && (p.x != last_.x || p.y != last_.y)) {
            const Pixels from = dragging_ ? last_ : start_;
            const Vec from_water = map(from, board, w, h, settings);
            const Vec to_water = map(p, board, w, h, settings);
            ecosystem.trim(from_water, to_water);
            if (trail_size_ == trail_.size()) {
                std::move(trail_.begin() + 1, trail_.end(), trail_.begin());
                --trail_size_;
            }
            trail_[trail_size_++] = {from_water, to_water, now};
            tap_time_.reset();
            dragging_ = true;
        }
        last_ = p;
    }

    void release(int64_t now, const BoardProfile& board, int w, int h,
                 Ecosystem& ecosystem, TouchMenu& menu, Settings& settings, unsigned local_minutes,
                 NetworkClock& network, bool clock_needs_sync)
    {
        last_input_ = now;
        if (menu.visible()) {
            tap_time_.reset();
            menu.release(start_, last_, board, w, h, ecosystem, settings, local_minutes, network);
            return;
        }
        if (dragging_ || now - press_time_ >= kLongPressUs) {
            return;
        }
        if (bottom_) {
            const int dx = start_.x - last_.x;
            const int dy = start_.y - last_.y;
            if (dx * dx + dy * dy <= 12 * 12) {
                open_menu(menu);
            }
            return;
        }
        if (clock_needs_sync && !settings.prism_enabled) {
            const auto hotzone = aquarium_clock_hotzone(board, w, h);
            if (hotzone.contains(start_.x, start_.y) && hotzone.contains(last_.x, last_.y)) {
                menu.open_clock();
                tap_time_.reset();
                return;
            }
        }

        const Vec to = map(last_, board, w, h, settings);
        const int dx = tap_.x - last_.x;
        const int dy = tap_.y - last_.y;
        if (tap_time_ && now - *tap_time_ <= kMultiTapUs && dx * dx + dy * dy <= 36 * 36) {
            ecosystem.cancel_pending_feed();
            ecosystem.knock(to);
            tap_time_.reset();
            return;
        }
        ecosystem.preview_feed(to, now + kMultiTapUs);
        tap_ = last_;
        tap_time_ = now;
    }

    std::array<SlashSegment, 24> trail_{};
    size_t trail_size_{};
    Pixels start_{};
    Pixels last_{};
    Pixels tap_{};
    int64_t press_time_{};
    std::optional<int64_t> tap_time_;
    std::optional<int64_t> last_input_;
    float hud_opacity_{};
    bool held_{};
    bool bottom_{};
    bool hold_allowed_{};
    bool dragging_{};
    bool consumed_{};
};

}
