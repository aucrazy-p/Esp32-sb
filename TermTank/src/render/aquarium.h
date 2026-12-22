#pragma once

#include <optional>
#include <span>

#include "canvas_rgb565.h"
#include "core/ecosystem.h"
#include "core/features.h"
#include "sys/storage_nvs.h"

namespace tt {

struct ClockDate {
    unsigned local_day;
    int month;
    int day;
    int weekday;
};

enum class ClockSyncState : uint8_t {
    Idle,
    Syncing,
    Failed,
};

struct ClockDisplay {
    unsigned minutes;
    bool known;
    std::optional<ClockDate> date;
    ClockSyncState sync_state = ClockSyncState::Idle;
};

inline constexpr int64_t kSlashLifeUs = 250'000;
inline constexpr int64_t kPrismNoticeUs = 2'500'000;

struct SlashSegment {
    Vec from;
    Vec to;
    int64_t time;
};

struct HoldProgress {
    Pixels position;
    float fraction;
};

struct AquariumInteraction {
    int64_t time;
    float hud_opacity;
    std::span<const SlashSegment> slash_trail;
    std::optional<HoldProgress> hold;
    bool menu_open{};
    int64_t companion_error_until{};
    int64_t prism_notice_until{};
};

PixelRect aquarium_viewport(const BoardProfile& profile, int w, int h, const Settings& settings);
PixelRect aquarium_menu_hotzone(const BoardProfile& profile, int w, int h);
PixelRect aquarium_clock_hotzone(const BoardProfile& profile, int w, int h);
PixelRect prism_clock_band(const BoardProfile& profile, PixelRect viewport, const Ecosystem& ecosystem);
Pixels aquarium_cell(const BoardProfile& profile, int w, int h);
void draw_aquarium(Canvas& canvas, const BoardProfile& profile, const Features& features, int w, int h,
                   const Ecosystem& ecosystem, const Settings& settings,
                   const AquariumInteraction& interaction, const std::optional<ClockDisplay>& clock);

}
