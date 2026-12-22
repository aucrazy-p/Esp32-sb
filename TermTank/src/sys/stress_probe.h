#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "bsp/board_hal.h"
#include "core/ecosystem.h"
#include "sys/storage_nvs.h"
#include "ui/touch_menu.h"

namespace tt {

class StressProbe {
public:
    static constexpr int64_t kMonkeySaveIntervalUs = 60'000'000;

    template <typename Refill>
    [[gnu::noinline]] void apply(std::string_view line, int64_t now, Ecosystem& ecosystem, Settings& settings, TouchMenu& menu,
               int width, int height, Refill&& refill)
    {
        width_ = width;
        height_ = height;
        const auto request = line.substr(std::string_view{"TT:TEST "}.size());
        std::string_view args = request;
        const auto command = next_word(args);
        const auto value = next_number(args);
        bool ok = true;
        if (command == "monkey") {
            monkey_seed_ = static_cast<uint32_t>(value.value_or(0));
            random_ = monkey_seed_ ? monkey_seed_ : 1;
            gesture_frames_ = 0;
            pressed_ = false;
        } else if (command == "fill") {
            refill(static_cast<uint32_t>(value.value_or(1)));
        } else if (command == "prism" && value) {
            settings.prism_enabled = *value != 0;
            if (const auto scale = next_number(args)) {
                settings.prism_viewport_scale = static_cast<uint8_t>(std::clamp<long>(*scale, 70, 100));
            }
        } else if (command == "clock" && value) {
            settings.clock_enabled = *value != 0;
        } else if (command == "sonar" && value) {
            settings.sonar_visible = *value != 0;
        } else if (command == "theme" && value) {
            settings.theme = static_cast<uint8_t>(std::clamp<long>(*value, 0, 3));
        } else if (command == "menu" && value) {
            if (*value) {
                menu.open();
            } else {
                menu.close();
            }
        } else if (command == "feed") {
            ecosystem.preview_feed({width * .5f, height * .25f}, now);
        } else if (command == "knock") {
            ecosystem.knock({width * .5f, height * .5f});
        } else if (command == "hour") {
            ecosystem.announce_hour();
        } else if (command == "busy" && value) {
            ecosystem.set_companion_busy(*value ? std::optional{1.f} : std::nullopt);
        } else if (command == "stats") {
            report(now);
        } else {
            ok = false;
        }
        std::printf("TT:TEST %s %.*s\n", ok ? "ok" : "error", static_cast<int>(request.size()), request.data());
    }

    [[gnu::noinline]] TouchSample touch(TouchSample real, Ecosystem& ecosystem, int64_t now)
    {
        if (!monkey_seed_) {
            return real;
        }
        if (gesture_frames_ <= 0) {
            start_gesture(ecosystem, now);
        }
        --gesture_frames_;
        TouchSample sample{};
        switch (gesture_) {
        case Gesture::Idle:
            return {false, -1, -1};
        case Gesture::Hold:
            sample = {true, x_, y_};
            break;
        case Gesture::Move:
            x_ += dx_;
            y_ += dy_;
            sample = {true, x_, y_};
            break;
        case Gesture::Cancel:
            sample = {false, -1, -1, false, true};
            break;
        }
        if (gesture_frames_ <= 0 && gesture_ != Gesture::Cancel) {
            sample = {false, x_, y_, true};
        }
        pressed_ = sample.pressed;
        return sample;
    }

    bool allow_save(int64_t now)
    {
        if (!monkey_seed_) {
            return true;
        }
        if (now - last_save_ < kMonkeySaveIntervalUs) {
            return false;
        }
        last_save_ = now;
        return true;
    }

    [[gnu::noinline]] void report(int64_t now) const
    {
        std::printf("TT:STATS uptime_s=%u stack_free=%u heap_internal_free=%u heap_internal_min=%u "
                    "heap_psram_free=%u heap_psram_min=%u monkey=%u\n",
                    static_cast<unsigned>(now / 1'000'000),
                    static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
                    static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                    static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)),
                    static_cast<unsigned>(monkey_seed_));
    }

private:
    enum class Gesture : uint8_t { Idle, Hold, Move, Cancel };

    static std::string_view next_word(std::string_view& text)
    {
        while (text.starts_with(' ')) {
            text.remove_prefix(1);
        }
        const auto end = std::min(text.find(' '), text.size());
        const auto word = text.substr(0, end);
        text.remove_prefix(end);
        return word;
    }

    static std::optional<long> next_number(std::string_view& text)
    {
        const auto word = next_word(text);
        long value{};
        const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
        if (word.empty() || error != std::errc{} || end != word.data() + word.size()) {
            return std::nullopt;
        }
        return value;
    }

    uint32_t next()
    {
        random_ ^= random_ << 13;
        random_ ^= random_ >> 17;
        random_ ^= random_ << 5;
        return random_;
    }

    int range(int low, int high) { return low + static_cast<int>(next() % static_cast<uint32_t>(high - low + 1)); }

    void start_gesture(Ecosystem& ecosystem, int64_t now)
    {
        const int roll = range(1, 100);
        x_ = range(-20, width_ + 20);
        y_ = range(-20, height_ + 20);
        dx_ = dy_ = 0;
        if (roll <= 40) {
            gesture_ = Gesture::Hold;
            gesture_frames_ = range(1, 4);
        } else if (roll <= 62) {
            gesture_ = Gesture::Move;
            gesture_frames_ = range(3, 14);
            dx_ = range(-35, 35);
            dy_ = range(-35, 35);
        } else if (roll <= 68) {
            gesture_ = Gesture::Hold;
            gesture_frames_ = range(25, 90);
        } else if (roll <= 72) {
            gesture_ = pressed_ ? Gesture::Cancel : Gesture::Hold;
            gesture_frames_ = 2;
        } else if (roll <= 74) {
            ecosystem.preview_feed({static_cast<float>(range(0, width_)), height_ * .2f}, now);
            gesture_ = Gesture::Idle;
            gesture_frames_ = range(1, 20);
        } else {
            gesture_ = Gesture::Idle;
            gesture_frames_ = range(1, roll <= 97 ? 30 : 400);
        }
    }

    uint32_t monkey_seed_{};
    uint32_t random_{1};
    Gesture gesture_{Gesture::Idle};
    int gesture_frames_{};
    bool pressed_{};
    int x_{};
    int y_{};
    int dx_{};
    int dy_{};
    int width_{1};
    int height_{1};
    int64_t last_save_{};
};

}
