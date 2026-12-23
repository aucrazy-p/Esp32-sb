#pragma once

#include <cstdint>

namespace tt::holo {

enum class MusicAction {
    None,
    TogglePause,
    LevelChanged,
};

// Music controls for the Christmas tree, driven by the dedicated KEY button
// (GPIO4 on Waveshare ESP32-S3-Touch-LCD-1.54):
//   short press -> pause / resume
//   long press  -> cycle volume 1..5 (wraps back to 1)
// No multi-tap or tilt gesture is required to control the music.
class ChristmasMusic {
public:
    static ChristmasMusic& instance()
    {
        static ChristmasMusic music;
        return music;
    }

    void set_level(unsigned level);
    unsigned level() const { return level_; }
    void set_audio_available(bool available) { audio_available_ = available; }
    void reset();

    MusicAction key_tap(int64_t now_us);
    MusicAction key_long(int64_t now_us);

    bool paused() const;
    bool status_badge_visible(int64_t now_us) const;

    // Draws the play/pause icon or the five-segment volume bar directly onto
    // the 240x240 RGB565 frame.
    void draw_badge(uint16_t* pixels, int width, int height, int64_t now_us);

private:
    ChristmasMusic() = default;

    unsigned level_{2};
    bool audio_available_{};
    bool paused_{};
    int64_t status_badge_until_{};
    int64_t volume_badge_until_{};
};

}  // namespace tt::holo
