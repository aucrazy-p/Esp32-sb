#include "app_frame.h"

#include <algorithm>

#include "render/holo/ChristmasAudio.h"
#include "render/holo/ChristmasMusic.h"
#include "render/holo/Scene.h"
#include "sys/net_ntp.h"

#if defined(TT_WEB_CONSOLE) || !defined(ESP_PLATFORM)
#include "sys/web_console.h"
#include "sys/web_console_preview.h"
#endif

namespace tt {
namespace {

constexpr int64_t menu_idle_us = 120'000'000;
constexpr int64_t menu_fade_us = 10'000'000;
constexpr uint8_t idle_menu_brightness = 20;
constexpr int64_t night_fade_us = 60'000'000;

ClockSyncState clock_sync_state(NetworkClockStatus status)
{
    switch (status) {
    case NetworkClockStatus::Connecting:
    case NetworkClockStatus::Syncing:
        return ClockSyncState::Syncing;
    case NetworkClockStatus::NetworkNotFound:
    case NetworkClockStatus::AuthenticationFailed:
    case NetworkClockStatus::SaveFailed:
    case NetworkClockStatus::SyncFailed:
    case NetworkClockStatus::Error:
        return ClockSyncState::Failed;
    case NetworkClockStatus::Connected:
    case NetworkClockStatus::Off:
    case NetworkClockStatus::NoSavedNetwork:
    case NetworkClockStatus::Synchronized:
        return ClockSyncState::Idle;
    }
    return ClockSyncState::Idle;
}

}

AppFrame::AppFrame(const BoardProfile& board, const Features& features, int width, int height,
                   Settings& settings, Ecosystem& ecosystem, TouchMenu& menu, Gestures& gestures,
                   AquariumClock& clock, NetworkClock& network, int64_t now)
    : board_(board), features_(features), width_(width), height_(height), settings_(settings),
      ecosystem_(ecosystem), menu_(menu), gestures_(gestures), clock_(clock), network_(network),
      now_(now), menu_activity_us_(now), fade_start_us_(now),
      fade_from_(brightness_for(settings, features, std::nullopt)), fade_target_(fade_from_),
      local_minutes_(settings.clock_minutes), last_minutes_(settings.clock_minutes),
      clock_edit_(menu.clock_edit_revision())
{
    // Initialize the imported holographic-scene renderer once (palettes, glows, snow shapes).
    Scene::begin(nullptr);
}

void AppFrame::begin(int64_t now, float elapsed)
{
    now_ = now;
    accumulator_ += elapsed;
    clock_.network_update(network_.synchronized());
    const uint64_t utc = clock_.utc();
    if (utc != last_utc_) {
        ecosystem_.set_wall_clock(utc);
        last_utc_ = utc;
    }
    refresh_display_clock();
    before_ = settings_;
    menu_.update_network();
}

void AppFrame::poll_touch(TouchSample touch)
{
    if (mode_ == SceneMode::Christmas) {
        if (touch.pressed && !christmas_touch_latched_) {
            christmas_touch_latched_ = true;
            christmas_knock(now_, touch.x, 1);
        } else if (!touch.pressed) {
            christmas_touch_latched_ = false;
        }
        menu_activity_us_ = now_;
        return;
    }
    if (touch.pressed || touch.release_position) {
        menu_activity_us_ = now_;
    }
    gestures_.poll(touch, now_, board_, width_, height_, ecosystem_, menu_, settings_, local_minutes(), network_,
                   settings_.clock_enabled && !clock_.known());
}

bool AppFrame::apply_settings()
{
    const bool clock_changed = clock_edit_ != menu_.clock_edit_revision();
    if (clock_changed) {
        clock_edit_ = menu_.clock_edit_revision();
        clock_.adjust(settings_.clock_minutes, now_, settings_.utc_offset_minutes);
        last_minutes_ = settings_.clock_minutes;
    }
    if (before_.prism_enabled != settings_.prism_enabled ||
        before_.prism_viewport_scale != settings_.prism_viewport_scale) {
        refresh_viewport();
    }

    refresh_display_clock();
    const unsigned minutes = local_minutes();
    const bool offset_changed = before_.utc_offset_minutes != settings_.utc_offset_minutes;
    date_ = clock_.local_date(now_, last_utc_, settings_.utc_offset_minutes);
    if (date_) {
        ecosystem_.set_local_day(date_->local_day, offset_changed);
    }
    ecosystem_.set_daypart(clock_.daypart(minutes));
    if (!date_ && last_minutes_ >= 23 * 60 && minutes < 60) {
        ecosystem_.reset_today_feed_count();
    }
    if (!offset_changed && settings_.clock_enabled && minutes != last_minutes_ && minutes % 60 == 0) {
        ecosystem_.announce_hour();
    }
    last_minutes_ = minutes;
    return clock_changed || before_ != settings_;
}

void AppFrame::refresh_viewport()
{
    ecosystem_.set_viewport(aquarium_coordinates(aquarium_viewport(board_, width_, height_, settings_)));
}

void AppFrame::refresh_display_clock()
{
    local_minutes_ = clock_.local_minutes(now_, settings_.utc_offset_minutes);
}

uint8_t AppFrame::scheduled_brightness()
{
    const auto target = brightness_for(settings_, features_, known_minutes_);
    if (!features_.smart_night || !settings_.smart_night || !known_minutes_ ||
        settings_.prism_enabled != before_.prism_enabled ||
        settings_.brightness_level != before_.brightness_level ||
        settings_.prism_brightness_level != before_.prism_brightness_level) {
        fade_from_ = fade_target_ = target;
        return target;
    }
    const auto elapsed = now_ - fade_start_us_;
    const auto value = elapsed >= night_fade_us ? fade_target_
        : fade_from_ + (fade_target_ - fade_from_) * elapsed / night_fade_us;
    if (target != fade_target_) {
        fade_from_ = value;
        fade_target_ = target;
        fade_start_us_ = now_;
    }
    return value;
}

uint8_t AppFrame::brightness()
{
    known_minutes_ = clock_.known_minutes(now_, settings_.utc_offset_minutes);
    const auto target = scheduled_brightness();
    if (!features_.smart_night || !settings_.smart_night || !known_minutes_ ||
        !menu_.visible() || before_ != settings_) {
        menu_activity_us_ = now_;
        return target;
    }
    const auto fade = now_ - menu_activity_us_ - menu_idle_us;
    if (fade <= 0) {
        return target;
    }
    const auto dimmed = std::min(target, idle_menu_brightness);
    return fade >= menu_fade_us ? dimmed : target - (target - dimmed) * fade / menu_fade_us;
}

bool AppFrame::update_clock_layout()
{
    const bool visible = settings_.clock_enabled && (!settings_.prism_enabled || clock_.known());
    ecosystem_.set_clock_visible(visible);
    const bool prism_clock = visible && settings_.prism_enabled;
    if (prism_clock) {
        const auto viewport = aquarium_viewport(board_, width_, height_, settings_);
        ecosystem_.set_prism_clock(aquarium_coordinates(prism_clock_band(board_, viewport, ecosystem_)));
    } else {
        ecosystem_.set_prism_clock(std::nullopt);
    }
    return visible;
}

void AppFrame::confirm_feed()
{
    ecosystem_.confirm_feed_if_due(now_);
}

void AppFrame::step_ecosystem()
{
    while (accumulator_ >= kLogicStep) {
        ecosystem_.step(kLogicStep);
        accumulator_ -= kLogicStep;
    }
}

void AppFrame::toggle_prism(int64_t when)
{
    if (!features_.prism) {
        return;
    }
    settings_.prism_enabled = !settings_.prism_enabled;
    if (settings_.prism_enabled && !menu_.visible()) {
        gestures_.reset();
    }
    prism_notice_until_ = when + kPrismNoticeUs;
}

void AppFrame::set_scene(SceneMode mode)
{
    if (mode_ == mode) {
        return;
    }
    mode_ = mode;
    // Prism mode is aquarium-only; clear it so the tree renders unobstructed.
    if (mode_ == SceneMode::Christmas) {
        settings_.prism_enabled = false;
    }
    // Leave the menu and gestures in a clean state when switching scenes.
    menu_.close();
    gestures_.reset();
    holo::ChristmasMusic::instance().reset();
    holo::ChristmasAudio::instance().set_active(mode_ == SceneMode::Christmas && christmas_screen_active_);
    menu_activity_us_ = now_;
}

void AppFrame::toggle_scene()
{
    set_scene(mode_ == SceneMode::Aquarium ? SceneMode::Christmas : SceneMode::Aquarium);
}

void AppFrame::christmas_burst(int center_x)
{
    if (mode_ == SceneMode::Christmas) {
        Scene::snowfallBurst(center_x);
    }
}

void AppFrame::christmas_blizzard(int sign)
{
    if (mode_ == SceneMode::Christmas) {
        Scene::startBlizzard(sign);
    }
}

void AppFrame::set_christmas_audio_enabled(bool enabled)
{
    christmas_screen_active_ = enabled;
    holo::ChristmasAudio::instance().set_active(enabled && christmas_active());
}

holo::MusicAction AppFrame::christmas_knock(int64_t now_us, int column, int sign)
{
    if (mode_ != SceneMode::Christmas) {
        return holo::MusicAction::None;
    }
    const auto action = holo::ChristmasMusic::instance().tap(now_us, column, sign);
    switch (action) {
    case holo::MusicAction::Burst:
        Scene::snowfallBurst(column);
        break;
    case holo::MusicAction::Blizzard:
        Scene::startBlizzard(sign);
        break;
    default:
        break;
    }
    return action;
}

holo::MusicAction AppFrame::christmas_music_tick(int64_t now_us, float tilt)
{
    if (mode_ != SceneMode::Christmas) {
        return holo::MusicAction::None;
    }
    const auto action = holo::ChristmasMusic::instance().tick(now_us, tilt);
    if (action == holo::MusicAction::Blizzard) {
        Scene::startBlizzard(1);
    }
    return action;
}

// Both holo's rgb() and TermTank's TT_RGB565() emit standard RGB565 (R in the
// high 5 bits); each board's MADCTL RGB/BGR bit is calibrated at the board level.
// Leave this 0; flip to 1 only if red/blue look swapped on your specific panel.
#ifndef TT_HOLO_SWAP_RB
#define TT_HOLO_SWAP_RB 0
#endif

void AppFrame::draw_christmas(Canvas& canvas)
{
    uint16_t* pixels = canvas.data();
    Scene::setBuffer(pixels);
    Scene::frame(christmas_dt_, christmas_tilt_);
#if TT_HOLO_SWAP_RB
    const size_t count = static_cast<size_t>(Scene::Side) * Scene::Side;
    for (size_t i = 0; i < count; ++i) {
        const uint16_t v = pixels[i];
        pixels[i] = static_cast<uint16_t>(((v & 0x07E0u)) | ((v >> 11) & 0x001Fu) | ((v & 0x001Fu) << 11));
    }
#endif
    holo::ChristmasMusic::instance().draw_badge(pixels, width_, height_, now_);
    // The imported renderer writes raw RGB565 pixels; mark the full frame dirty.
    canvas.invalidate();
}

#if defined(TT_WEB_CONSOLE) || !defined(ESP_PLATFORM)
bool AppFrame::update_console(WebConsole& console, bool enabled, bool provisioning_busy,
                              bool screen_visible, int64_t console_now)
{
    const bool online = enabled && !provisioning_busy && network_.online();
    console.set_available(online);
    const bool clear_pairing = menu_.take_clear_pairing();
    if (online) {
        console.apply(console_now, settings_, ecosystem_, screen_visible && !menu_.visible(), clear_pairing);
    } else if (clear_pairing) {
        console.clear_pairings();
    }
    menu_.set_console_status(enabled, console.paired_count());
    return online;
}
#endif

void AppFrame::prepare_display(bool clock_visible, float elapsed, int64_t companion_error_until,
                               std::optional<float> feed_hold)
{
    display_clock_ = clock_visible
        ? std::optional{ClockDisplay{local_minutes(), clock_.known(), date_,
                                    settings_.ntp_enabled ? clock_sync_state(network_.status()) : ClockSyncState::Idle}}
        : std::nullopt;
    interaction_ = gestures_.interaction(now_, elapsed, menu_.visible());
    interaction_.companion_error_until = companion_error_until;
    interaction_.prism_notice_until = prism_notice_until_;
    if (feed_hold) {
        const auto viewport = aquarium_viewport(board_, width_, height_, settings_);
        interaction_.hold = HoldProgress{{viewport.x + viewport.w / 2, viewport.y + viewport.h / 2}, *feed_hold};
    }
}

void AppFrame::draw(Canvas& canvas, const ConsoleFrame& console)
{
    if (mode_ == SceneMode::Christmas) {
        draw_christmas(canvas);
        return;
    }
    if (menu_.prepare_background(canvas, board_, width_, height_, ecosystem_, settings_, known_minutes_, network_)) {
        draw_aquarium(canvas, board_, features_, width_, height_, ecosystem_, settings_, interaction_, display_clock_);
    }
    menu_.draw(canvas, board_, width_, height_, ecosystem_, settings_, known_minutes_, network_);

#if defined(TT_WEB_CONSOLE) || !defined(ESP_PLATFORM)
    if (console.preview && console.preview->active()) {
        const bool prism_view = settings_.prism_enabled && !menu_.visible() && !interaction_.hold &&
                                interaction_.prism_notice_until <= now_ && interaction_.companion_error_until <= now_;
        const auto viewport = prism_view ? aquarium_viewport(board_, width_, height_, settings_)
                                         : PixelRect{0, 0, width_, height_};
        console.preview->capture(now_, console.pixels,
                                 {width_, height_, viewport, prism_view && settings_.prism_mirror_h,
                                  prism_view && settings_.prism_mirror_v});
    }
    if (console.console) {
        const int64_t time = console.clock ? console.clock() : now_;
        if (const auto code = console.console->pair_code(time)) {
            menu_.draw_pair_code(canvas, board_, width_, height_, settings_, *code);
        }
    }
#else
    (void)console;
#endif
}

}
