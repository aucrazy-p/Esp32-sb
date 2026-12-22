#pragma once

#include "gestures.h"

namespace tt {

class Buttons {
public:
    static constexpr int64_t kDebounceUs = 30'000;

    enum class FeedAction { None, Feed, Knock, TogglePrism };

    struct Actions {
        FeedAction feed{};
        bool toggle_display{};
        bool power_off{};
        bool ignore_touch{};
    };

    explicit Buttons(bool power_held_at_boot = false, bool can_power_off = false)
        : power_consumed_(power_held_at_boot), can_power_off_(can_power_off) {}

    Actions poll(const ButtonSample& sample, const TouchSample& touch, int64_t now, bool menu_open)
    {
        const bool feed_changed = feed_.poll(sample.feed, now);
        const bool power_changed = power_.poll(sample.power, now);
        const bool power_released = power_changed && !power_.pressed && !power_consumed_;
        const bool power_click = power_released && power_.held_for() < kLongHoldUs;
        const bool power_off = power_released && !power_click && can_power_off_;
        if (!power_.pressed && !power_.raw) {
            power_consumed_ = false;
        }

        const bool touch_active = !touch.cancelled && (touch.pressed || touch.release_position);
        Actions actions{.ignore_touch = screen_off_ || consume_touch_};
        if (!touch.pressed) {
            consume_touch_ = false;
        }
        if (touch_active || touch_was_pressed_) {
            last_feed_tap_.reset();
        }
        touch_was_pressed_ = touch.pressed;

        if (power_click || power_off) {
            consume_touch_ = touch.pressed;
            block_feed();
            actions.toggle_display = power_click;
            actions.power_off = power_off;
            actions.ignore_touch = true;
            return actions;
        }
        if (screen_off_) {
            if (!feed_.pressed && !feed_.raw) {
                feed_consumed_ = false;
            }
            return actions;
        }
        if (menu_open) {
            block_feed();
            return actions;
        }

        if (feed_.pressed) {
            if (!feed_consumed_ && feed_.raw && now - feed_.pressed_at >= kLongHoldUs) {
                block_feed();
                actions.feed = FeedAction::TogglePrism;
            }
            return actions;
        }

        const bool consumed = feed_consumed_;
        if (!feed_.raw) {
            feed_consumed_ = false;
        }
        if (!feed_changed || consumed) {
            return actions;
        }

        if (feed_.held_for() >= kLongHoldUs) {
            last_feed_tap_.reset();
            actions.feed = FeedAction::TogglePrism;
        } else if (last_feed_tap_ && now - *last_feed_tap_ <= kMultiTapUs) {
            last_feed_tap_.reset();
            actions.feed = FeedAction::Knock;
        } else {
            last_feed_tap_ = now;
            actions.feed = FeedAction::Feed;
        }
        return actions;
    }

    void discard_partial(const ButtonSample& levels, const TouchSample& touch)
    {
        feed_ = {};
        power_ = {};
        feed_consumed_ = levels.feed;
        power_consumed_ = levels.power;
        consume_touch_ = touch.pressed || touch.cancelled;
        last_feed_tap_.reset();
    }

    bool screen_off() const { return screen_off_; }
    void set_screen_off(bool off) { screen_off_ = off; }

    void block_feed()
    {
        feed_consumed_ = feed_.pressed || feed_.raw;
        last_feed_tap_.reset();
    }

    std::optional<float> feed_hold_progress(int64_t now) const
    {
        const auto age = now - feed_.pressed_at;
        if (!feed_.pressed || !feed_.raw || feed_consumed_ || age < kHoldProgressUs || age >= kLongHoldUs) {
            return std::nullopt;
        }
        return static_cast<float>(age - kHoldProgressUs) / (kLongHoldUs - kHoldProgressUs);
    }

private:
    static constexpr int64_t kLongHoldUs = 1'000'000;

    struct Key {
        bool raw{};
        bool pressed{};
        int64_t raw_since{};
        int64_t pressed_at{};

        bool poll(bool active, int64_t now)
        {
            if (active != raw) {
                raw = active;
                raw_since = now;
            }
            if (raw == pressed || now - raw_since < kDebounceUs) {
                return false;
            }
            pressed = raw;
            if (pressed) {
                pressed_at = raw_since;
            }
            return true;
        }

        int64_t held_for() const { return raw_since - pressed_at; }
    };

    Key feed_{};
    Key power_{};
    std::optional<int64_t> last_feed_tap_{};
    bool feed_consumed_{};
    bool power_consumed_{};
    bool can_power_off_{};
    bool screen_off_{};
    bool consume_touch_{};
    bool touch_was_pressed_{};
};

}
