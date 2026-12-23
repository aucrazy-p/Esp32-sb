#include "ChristmasMusic.h"

#include <algorithm>

#include "ChristmasAudio.h"
#include "Scene.h"

namespace tt::holo {
namespace {

constexpr unsigned kGapMs = 330;
constexpr int64_t kStatusBadgeUs = 1'100'000;

void music_badge(uint16_t* frame, unsigned count, bool show, bool paused)
{
    if (!show && !count) return;
    for (int y = -11; y <= 11; ++y) {
        for (int x = -11; x <= 11; ++x) {
            const int r = x * x + y * y;
            if (r > 121) continue;
            bool mark = false;
            if (show) {
                const int ax = x < 0 ? -x : x;
                const int ay = y < 0 ? -y : y;
                mark = paused ? (ax >= 2 && ax <= 4 && ay <= 5) : (x >= -3 && x <= 6 && ay * 2 <= 6 - x);
            } else {
                for (unsigned i = 0; i < count; ++i) {
                    const int dx = x - (static_cast<int>(i) * 6 - static_cast<int>(count - 1) * 3);
                    if (dx * dx + y * y <= 4) mark = true;
                }
            }
            frame[(y + 17) * 240 + x + 222] = mark ? 0xffb8 : r >= 105 ? 0x5e79 : 0x08e5;
        }
    }
}

void volume_badge(uint16_t* frame, unsigned level, int direction)
{
    for (int y = -7; y <= 7; ++y) {
        for (int x = -48; x <= 48; ++x) {
            const int ax = x < 0 ? -x : x;
            const int ay = y < 0 ? -y : y;
            const int dx = ax > 41 ? ax - 41 : 0;
            if (dx * dx + y * y > 49) continue;
            uint16_t ink = dx * dx + y * y >= 40 ? 0x3492 : 0x08c5;
            if (ax <= 31 && ay <= 3) {
                const unsigned k = (x + 31) / 13;
                const int offset = (x + 31) % 13;
                if (offset < 11 && !(ay == 3 && (offset == 0 || offset == 10))) {
                    const bool lit = k < level;
                    ink = lit ? (ay == 3 ? 0x34f3 : ay == 2 ? 0x47f9 : 0xaffd) : 0x19c9;
                    if (lit && k + 1 == level && ay < 3) ink = 0xff39;
                }
            }
            if ((ay == 0 && ax >= 36 && ax <= 44) || (x == 40 && ay <= 4)) {
                ink = direction * x > 0 ? 0xff23 : 0xffff;
            }
            frame[(10 + y) * 240 + 120 + x] = ink;
        }
    }
}

}  // namespace

void ChristmasMusic::set_level(unsigned level)
{
    level_ = level >= 1 && level <= 5 ? level : 4;
    ChristmasAudio::instance().set_level(level_);
}

bool ChristmasMusic::paused() const
{
    return audio_available_ ? ChristmasAudio::instance().paused() : paused_;
}

void ChristmasMusic::reset()
{
    count_ = 0;
    pending_blizzard_ = false;
    volume_active_ = false;
    volume_moved_ = volume_repeat_ = false;
    direction_ = 0;
    status_badge_until_ = 0;
}

MusicAction ChristmasMusic::tap(int64_t now_us, int column, int sign)
{
    const uint32_t ms = static_cast<uint32_t>(now_us / 1000);
    if (volume_active_) return MusicAction::None;
    if (count_ && ms - last_knock_ms_ > kGapMs) {
        count_ = 0;
        pending_blizzard_ = false;
    }
    last_knock_ms_ = ms;
    last_column_ = column;
    last_sign_ = sign;
    ++count_;
    if (count_ == 1) {
        return MusicAction::Burst;
    }
    if (count_ == 2) {
        // Defer the blizzard briefly: a third/fourth knock repurposes the group.
        pending_blizzard_ = true;
        return MusicAction::None;
    }
    if (count_ == 3) {
        pending_blizzard_ = false;
        count_ = 0;
        paused_ = !paused();
        if (audio_available_) ChristmasAudio::instance().set_paused(paused_);
        status_badge_until_ = now_us + kStatusBadgeUs;
        return MusicAction::TogglePause;
    }
    pending_blizzard_ = false;
    count_ = 0;
    volume_active_ = true;
    volume_moved_ = volume_repeat_ = false;
    direction_ = 0;
    volume_entered_ms_ = volume_last_lean_ms_ = volume_since_ms_ = ms;
    status_badge_until_ = 0;
    return MusicAction::EnterVolume;
}

MusicAction ChristmasMusic::tick(int64_t now_us, float tilt)
{
    const uint32_t ms = static_cast<uint32_t>(now_us / 1000);
    MusicAction action = MusicAction::None;
    if (count_ && ms - last_knock_ms_ > kGapMs) {
        if (pending_blizzard_ && count_ == 2) action = MusicAction::Blizzard;
        count_ = 0;
        pending_blizzard_ = false;
    }
    if (!volume_active_) return action;

    // Volume mode mirrors upstream Volume.h: settle 300 ms, lean > 0.14,
    // first step after 180 ms, repeat every 550 ms, exit after ~2 s idle.
    if (ms - volume_entered_ms_ < 300) return action;
    int d = tilt > .14f ? 1 : tilt < -.14f ? -1 : 0;
    if (direction_ && tilt * direction_ > .085f) d = direction_;
    if (d != direction_) {
        direction_ = d;
        volume_since_ms_ = ms;
        volume_repeat_ = false;
    }
    if (d) {
        volume_last_lean_ms_ = ms;
        if (ms - volume_since_ms_ >= (volume_repeat_ ? 550u : 180u)) {
            if (d > 0 && level_ < 5) ++level_;
            if (d < 0 && level_ > 1) --level_;
            volume_since_ms_ = ms;
            volume_repeat_ = volume_moved_ = true;
            ChristmasAudio::instance().set_level(level_);
            action = MusicAction::LevelChanged;
        }
    }
    if (ms - volume_entered_ms_ >= 15000 || ms - volume_last_lean_ms_ >= (volume_moved_ ? 2000u : 5000u)) {
        volume_active_ = false;
        direction_ = 0;
        return MusicAction::ExitVolume;
    }
    return action;
}

bool ChristmasMusic::status_badge_visible(int64_t now_us) const
{
    return status_badge_until_ > now_us;
}

void ChristmasMusic::draw_badge(uint16_t* pixels, int width, int height, int64_t now_us)
{
    if (!pixels || width != Scene::Side || height != Scene::Side) return;
    if (volume_active_) {
        volume_badge(pixels, level_, direction_);
    } else {
        music_badge(pixels, count_, now_us < status_badge_until_ && !count_, paused());
    }
}

}  // namespace tt::holo
