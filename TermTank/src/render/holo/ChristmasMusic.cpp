#include "ChristmasMusic.h"

#include "ChristmasAudio.h"
#include "Scene.h"

namespace tt::holo {
namespace {

constexpr int64_t kBadgeUs = 1'300'000;

void music_badge(uint16_t* frame, bool paused)
{
    for (int y = -11; y <= 11; ++y) {
        for (int x = -11; x <= 11; ++x) {
            const int r = x * x + y * y;
            if (r > 121) continue;
            const int ax = x < 0 ? -x : x;
            const int ay = y < 0 ? -y : y;
            const bool mark = paused ? (ax >= 2 && ax <= 4 && ay <= 5) : (x >= -3 && x <= 6 && ay * 2 <= 6 - x);
            frame[(y + 17) * 240 + x + 222] = mark ? 0xffb8 : r >= 105 ? 0x5e79 : 0x08e5;
        }
    }
}

void volume_badge(uint16_t* frame, unsigned level)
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
                ink = 0xff23;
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
    status_badge_until_ = 0;
    volume_badge_until_ = 0;
    paused_ = false;
    if (audio_available_) ChristmasAudio::instance().set_paused(false);
}

MusicAction ChristmasMusic::key_tap(int64_t now_us)
{
    paused_ = !paused();
    if (audio_available_) ChristmasAudio::instance().set_paused(paused_);
    status_badge_until_ = now_us + kBadgeUs;
    volume_badge_until_ = 0;
    return MusicAction::TogglePause;
}

MusicAction ChristmasMusic::key_long(int64_t now_us)
{
    level_ = level_ % 5 + 1;
    ChristmasAudio::instance().set_level(level_);
    volume_badge_until_ = now_us + kBadgeUs;
    status_badge_until_ = 0;
    return MusicAction::LevelChanged;
}

bool ChristmasMusic::status_badge_visible(int64_t now_us) const
{
    return status_badge_until_ > now_us || volume_badge_until_ > now_us;
}

void ChristmasMusic::draw_badge(uint16_t* pixels, int width, int height, int64_t now_us)
{
    if (!pixels || width != Scene::Side || height != Scene::Side) return;
    if (now_us < status_badge_until_) {
        music_badge(pixels, paused());
    } else if (now_us < volume_badge_until_) {
        volume_badge(pixels, level_);
    }
}

}  // namespace tt::holo
