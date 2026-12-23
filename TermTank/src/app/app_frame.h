#pragma once

#include <optional>

#include "render/holo/ChristmasMusic.h"
#include "ui/gestures.h"

namespace tt {

inline constexpr int kLogicHz = 50;
inline constexpr float kLogicStep = 1.f / kLogicHz;

class ConsolePreview;
class WebConsole;

enum class SceneMode { Aquarium, Christmas };

struct ConsoleFrame {
    ConsolePreview* preview{};
    const uint16_t* pixels{};
    WebConsole* console{};
    int64_t (*clock)(){};
};

constexpr Rect aquarium_coordinates(PixelRect viewport)
{
    return {static_cast<float>(viewport.x), static_cast<float>(viewport.y),
            static_cast<float>(viewport.w), static_cast<float>(viewport.h)};
}

class AppFrame {
public:
    AppFrame(const BoardProfile& board, const Features& features, int width, int height,
             Settings& settings, Ecosystem& ecosystem, TouchMenu& menu, Gestures& gestures,
             AquariumClock& clock, NetworkClock& network, int64_t now);

    void begin(int64_t now, float elapsed);
    void poll_touch(TouchSample touch);
    bool apply_settings();
    void refresh_viewport();
    unsigned local_minutes() const { return local_minutes_; }
    std::optional<unsigned> known_minutes() const { return known_minutes_; }
    void refresh_display_clock();
    uint8_t brightness();
    bool update_clock_layout();
    void confirm_feed();
    void step_ecosystem();
    void toggle_prism(int64_t when);

    // Dual-scene (aquarium + holographic Christmas tree) mode control.
    SceneMode mode() const { return mode_; }
    bool christmas_active() const { return mode_ == SceneMode::Christmas; }
    void toggle_scene();
    void set_scene(SceneMode mode);
    void christmas_burst(int center_x);
    void christmas_blizzard(int sign);
    holo::MusicAction christmas_knock(int64_t now_us, int column, int sign);
    holo::MusicAction christmas_music_tick(int64_t now_us, float tilt);
    void set_christmas_audio_enabled(bool enabled);
    void set_christmas_tilt(float tilt) { christmas_tilt_ = tilt; }
    void set_christmas_dt(float dt) { christmas_dt_ = dt < 0.10f ? (dt > 0.f ? dt : 0.f) : 0.10f; }
    void draw_christmas(Canvas& canvas);

#if defined(TT_WEB_CONSOLE) || !defined(ESP_PLATFORM)
    bool update_console(WebConsole& console, bool enabled, bool provisioning_busy,
                        bool screen_visible, int64_t console_now);
#endif

    void prepare_display(bool clock_visible, float elapsed, int64_t companion_error_until,
                         std::optional<float> feed_hold = {});
    void draw(Canvas& canvas, const ConsoleFrame& console = {});

private:
    uint8_t scheduled_brightness();

    const BoardProfile& board_;
    const Features& features_;
    const int width_;
    const int height_;
    Settings& settings_;
    Ecosystem& ecosystem_;
    TouchMenu& menu_;
    Gestures& gestures_;
    AquariumClock& clock_;
    NetworkClock& network_;
    int64_t now_{};
    int64_t menu_activity_us_{};
    int64_t fade_start_us_{};
    uint8_t fade_from_{};
    uint8_t fade_target_{};
    uint64_t last_utc_{};
    unsigned local_minutes_{};
    unsigned last_minutes_{};
    uint32_t clock_edit_{};
    int64_t prism_notice_until_{};
    SceneMode mode_{SceneMode::Aquarium};
    float christmas_tilt_{};
    float christmas_dt_{1.f / 30.f};
    bool christmas_screen_active_{true};
    bool christmas_touch_latched_{};
    float accumulator_ = kLogicStep;
    Settings before_{};
    std::optional<ClockDate> date_;
    std::optional<unsigned> known_minutes_;
    std::optional<ClockDisplay> display_clock_;
    AquariumInteraction interaction_{};
};

}
