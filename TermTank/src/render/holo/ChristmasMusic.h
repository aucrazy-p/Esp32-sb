#pragma once

#include <cstdint>

namespace tt::holo {

enum class MusicAction {
    None,
    Burst,
    Blizzard,
    TogglePause,
    EnterVolume,
    ExitVolume,
    LevelChanged,
};

// Knock-counting, pause and tilt-volume state machine for the music Christmas
// tree. Ported from superhq221/holo-christmas-tree music/PointSanta Controls.h
// and Volume.h, adapted to TermTank's unified touch/button/IMU event stream.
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

    MusicAction tap(int64_t now_us, int column, int sign);
    MusicAction tick(int64_t now_us, float tilt);

    bool paused() const;
    bool volume_active() const { return volume_active_; }
    int volume_direction() const { return direction_; }
    unsigned pending_knocks() const { return count_; }
    bool status_badge_visible(int64_t now_us) const;

    // Draws the upstream status dot / pause-play icon or the five-segment
    // volume bar directly onto the 240x240 RGB565 frame.
    void draw_badge(uint16_t* pixels, int width, int height, int64_t now_us);

private:
    ChristmasMusic() = default;

    unsigned level_{4};
    unsigned count_{};
    unsigned last_knock_ms_{};
    int last_column_{120};
    int last_sign_{1};
    bool pending_blizzard_{};
    bool audio_available_{};
    bool paused_{};
    bool volume_active_{};
    bool volume_moved_{};
    bool volume_repeat_{};
    int direction_{};
    int64_t status_badge_until_{};
    uint32_t volume_entered_ms_{};
    uint32_t volume_last_lean_ms_{};
    uint32_t volume_since_ms_{};
};

}  // namespace tt::holo
