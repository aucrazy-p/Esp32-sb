#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app/app_frame.h"
#include "app/save_schedule.h"
#include "board_profiles.h"
#include "bsp/board_hal.h"
#include "bsp/frame_presenter.h"
#include "render/aquarium.h"
#include "render/holo/ChristmasAudio.h"
#include "render/holo/ChristmasMusic.h"
#include "sys/net_ntp.h"
#include "sys/provisioning.h"
#include "sys/usb_companion.h"
#include "bsp/button_sampler.h"
#ifdef TT_WEB_CONSOLE
#include "esp_app_desc.h"
#include "sys/web_console.h"
#include "sys/web_console_http.h"
#endif
#include "ui/gestures.h"
#include "ui/touch_menu.h"
#ifdef TT_STRESS_TEST
#include "sys/stress_probe.h"
#endif

namespace tt {
namespace {

constexpr char tag[] = "termtank";
constexpr int64_t frame_us = active_board_profile.render.frame_interval_us;
constexpr int64_t panel_retry_us = 1'000'000;

struct FrameTimings {
    static constexpr int64_t window_us = 10'000'000;
    int64_t previous_end{};
    int64_t interval_sum{};
    int64_t logic_sum{};
    int64_t draw_sum{};
    int64_t present_sum{};
    int64_t longest{};
    std::array<unsigned, 101> interval_ms{};
    unsigned samples{};
    unsigned late{};

    void record(const PresentedFrame& frame)
    {
        if (previous_end) {
            const auto interval = frame.end - previous_end;
            interval_sum += interval;
            logic_sum += frame.draw - frame.start;
            draw_sum += frame.draw_end - frame.draw;
            present_sum += frame.end - frame.transfer;
            longest = std::max(longest, interval);
            const auto ms = std::min<int64_t>((interval + 999) / 1000, interval_ms.size() - 1);
            ++interval_ms[ms];
            ++samples;
            late += interval > 33'333;
        }
        previous_end = frame.end;
    }

    unsigned percentile_ms(unsigned percent) const
    {
        unsigned count = 0;
        for (unsigned ms = 0; ms + 1 < interval_ms.size(); ++ms) {
            count += interval_ms[ms];
            if (count * 100 >= samples * percent) {
                return ms;
            }
        }
        return static_cast<unsigned>((longest + 999) / 1000);
    }

    void report(const Ecosystem& ecosystem, bool menu, bool prism)
    {
        ESP_LOGI(tag, "%.1f fps; %u bytes internal heap free; %u bytes PSRAM free",
                 samples * 1.e6 / interval_sum,
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
        ESP_LOGI(tag, "frame_us samples=%u interval=%u logic=%u draw=%u present=%u late30=%u "
                      "p95_ms<=%u p99_ms<=%u max_us=%u fish=%u weeds=%u particles=%u menu=%u prism=%u",
                 samples, static_cast<unsigned>(interval_sum / samples), static_cast<unsigned>(logic_sum / samples),
                 static_cast<unsigned>(draw_sum / samples), static_cast<unsigned>(present_sum / samples), late,
                 percentile_ms(95), percentile_ms(99), static_cast<unsigned>(longest),
                 static_cast<unsigned>(ecosystem.fish().size()), static_cast<unsigned>(ecosystem.weeds().size()),
                 static_cast<unsigned>(ecosystem.particles().size()), static_cast<unsigned>(menu),
                 static_cast<unsigned>(prism));
        const auto end = previous_end;
        *this = {};
        previous_end = end;
    }
};

void wait_for_frame(int64_t until)
{
    const int64_t remaining = std::max<int64_t>(0, until - esp_timer_get_time());
    // Block for at least one tick so the idle task can run even when every frame is late.
    vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(remaining / 1000)));
}

[[gnu::noinline]] bool restore_aquarium(Storage& storage, Settings& settings, Ecosystem& ecosystem,
                                         const BoardProfile& profile, const Features& features, int width, int height)
{
    EcosystemSave saved{};
    const auto storage_status = storage.init();
    const auto load_status = storage_status == ESP_OK ? storage.load(profile, features, settings, saved) : storage_status;
    const auto vp = aquarium_viewport(profile, width, height, settings);
    const Pixels cell = aquarium_cell(profile, width, height);
    const bool restored = ecosystem.init(profile, aquarium_coordinates(vp), esp_random(),
                                         load_status == ESP_OK ? &saved : nullptr,
                                         {static_cast<float>(cell.x), static_cast<float>(cell.y)});
    const bool storage_ready = storage_status == ESP_OK &&
                               (load_status == ESP_OK || load_status == ESP_ERR_NVS_NOT_FOUND) && restored;
    if (storage_status != ESP_OK) {
        ESP_LOGW(tag, "Aquarium storage unavailable; automatic saving disabled: %s", esp_err_to_name(storage_status));
    } else if (load_status != ESP_OK && load_status != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(tag, "Aquarium save could not be read; automatic saving disabled: %s", esp_err_to_name(load_status));
    } else if (!restored) {
        ESP_LOGW(tag, "Aquarium save rejected; automatic saving disabled");
    }
    return storage_ready;
}

[[gnu::noinline]] esp_err_t save_aquarium(const Storage& storage, const Settings& settings,
                                         const Ecosystem& ecosystem, unsigned local_minutes)
{
    Settings snapshot = settings;
    snapshot.clock_minutes = static_cast<uint16_t>(local_minutes);
    return storage.save(snapshot, ecosystem.save());
}

#ifdef TT_STRESS_TEST
[[gnu::noinline]] void stress_refill(Ecosystem& ecosystem, const BoardProfile& profile, const Settings& settings,
                                     int width, int height, uint32_t seed)
{
    static EcosystemSave snapshot;
    const auto viewport = aquarium_coordinates(aquarium_viewport(profile, width, height, settings));
    const Pixels cell = aquarium_cell(profile, width, height);
    const Vec character_cell{static_cast<float>(cell.x), static_cast<float>(cell.y)};
    snapshot = {};
    snapshot.points = 1000;
    snapshot.unlocked_mask = static_cast<uint16_t>((1u << SPECIES_COUNT) - 1);
    ecosystem.init(profile, viewport, seed, &snapshot, character_cell);
    uint32_t pick = seed | 1u;
    for (int misses = 0; misses < 4 * SPECIES_COUNT;) {
        pick = pick * 1664525u + 1013904223u;
        misses = ecosystem.add_fish(static_cast<SpeciesId>((pick >> 16) % SPECIES_COUNT)) ? 0 : misses + 1;
    }
    while (ecosystem.add_weed()) {
    }
    snapshot = ecosystem.save();
    for (uint8_t i = 0; i < snapshot.weed_count; ++i) {
        snapshot.weed_heights[i] = kMaximumWeedHeight;
    }
    ecosystem.init(profile, viewport, seed, &snapshot, character_cell);
}
#endif

void run()
{
    const BoardProfile& profile = active_board_profile;
    ESP_LOGI(tag, "Reset reason: %d", esp_reset_reason());
    BoardHal board;
    auto board_init = board.init();
    ESP_ERROR_CHECK(board_init.error);
    const auto features = features_for(profile, board_init.caps);
    Buttons buttons{board.read_buttons().power, board_init.power_off != nullptr};
    const auto [width, height] = board.dimensions();
    auto* frame = static_cast<uint16_t*>(heap_caps_aligned_alloc(CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE,
        static_cast<size_t>(width) * height * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ESP_ERROR_CHECK(frame ? ESP_OK : ESP_ERR_NO_MEM);
    Canvas canvas(frame, width, height);
    const auto& boot_palette = TT_THEMES[profile.scene.default_theme];
    canvas.clear(0);
    const auto boot_font = profile.ui.compact ? FontFace::EcoSmall : FontFace::EcoLarge;
    canvas.centered(width / 2, height / 2 - Canvas::line_height(boot_font) / 2, "TERMTANK // INIT...", boot_font,
                    boot_palette.slots[COLOR_SLOT_PRIMARY]);
    if (features.brightness) {
        ESP_ERROR_CHECK(board.set_brightness(kStandardBrightness));
    }
    ESP_ERROR_CHECK(board.present(frame));
    const int64_t boot_until = esp_timer_get_time() + 1'000'000;

    Storage storage;
    holo::ChristmasMusic::instance().set_audio_available(holo::ChristmasAudio::instance().available());
    holo::ChristmasMusic::instance().set_level(storage.load_music_volume());
    static Settings settings = default_settings_for(profile);
    static Ecosystem ecosystem;
    const bool storage_ready = restore_aquarium(storage, settings, ecosystem, profile, features, width, height);
    wait_for_frame(boot_until);
    static AquariumClock clock{settings.clock_minutes, esp_timer_get_time()};
    static NetworkClock network;
    static Provisioning provisioning;
    network.connect_saved();
    std::optional<uint8_t> brightness;
    if (features.brightness) {
        brightness = brightness_for(settings, features, std::nullopt);
        ESP_ERROR_CHECK(board.set_brightness(*brightness));
    }
    int64_t brightness_retry_at = 0;
    int64_t present_retry_at = 0;
    bool full_refresh = true;

    static Gestures gestures;
    static TouchMenu menu;
    menu.set_features(features);
    if (storage.needs_language_setup()) {
        menu.begin_language_setup();
    }
    menu.set_provisioning(provisioning);
    UsbCompanion companion;
    companion.init();
#ifdef TT_STRESS_TEST
    static StressProbe probe;
    ESP_LOGI(tag, "Stress probe enabled");
    const auto refill = [&](uint32_t seed) { stress_refill(ecosystem, profile, settings, width, height, seed); };
#endif
    int64_t previous = esp_timer_get_time();
    int64_t deadline = previous;
    static AppFrame app(profile, features, width, height, settings, ecosystem, menu, gestures, clock, network, previous);
    if (storage_ready && storage.load_scene_mode() == 1) {
        app.set_scene(SceneMode::Christmas);
    }
    SaveSchedule saves;
    saves.reset(previous, ecosystem.urgent_revision(), storage.loaded_legacy());
    static FrameTimings timings;
#ifdef TT_WEB_CONSOLE
    static WebConsole console;
    static ConsoleHttp console_http;
    static ConsolePreview console_preview([](size_t bytes) {
        return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }, heap_caps_free);
    console.init(esp_fill_random, &storage, [](void* context, const ConsoleTokens& tokens) {
        return static_cast<Storage*>(context)->save_console_tokens(tokens) == ESP_OK;
    }, features, storage.load_console_tokens());
    bool console_enabled = storage.load_console_enabled();
    menu.set_console_status(console_enabled, console.paired_count());
    const char* console_version = esp_app_get_description()->version;
    unsigned console_fps = 0;
    unsigned console_heap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    unsigned console_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
#endif
    static FramePresenter presenter(board, canvas, frame, width, height);
    board_init.caps.asynchronous_present = presenter.asynchronous();
    if (profile.hardware.is_amoled) {
        ESP_LOGI(tag, "AMOLED display pipeline: %s", board_init.caps.asynchronous_present ? "asynchronous" : "synchronous");
    }
    const auto finish_present = [&] {
        if (auto delivery = presenter.finish()) {
            if (delivery->result == ESP_OK) {
                timings.record(*delivery);
            } else {
                ESP_LOGW(tag, "Presenting aquarium failed: %s", esp_err_to_name(delivery->result));
                full_refresh = true;
                present_retry_at = delivery->end + panel_retry_us;
                timings = {};
            }
        }
    };

    int64_t next_battery_sample = 0;
    static ButtonSampler button_samples;
    ESP_ERROR_CHECK(button_samples.start(board));

    while (true) {
        const int64_t now = esp_timer_get_time();
        const float elapsed = std::min(0.133f, static_cast<float>(now - previous) * 1.e-6f);
        previous = now;

#ifdef TT_WEB_CONSOLE
        provisioning.tick(now, console_http.stopped());
#else
        provisioning.tick(now, true);
#endif
        network.tick(now, settings.ntp_enabled && !provisioning.busy());
        app.begin(now, elapsed);
        const bool touch_disabled = !features.touch || (settings.prism_enabled && !menu.visible());
#ifdef TT_STRESS_TEST
        const auto touch = touch_disabled ? TouchSample{} : probe.touch(board.read_touch(), ecosystem, now);
#else
        const auto touch = touch_disabled ? TouchSample{} : board.read_touch();
#endif
        const auto& batch = button_samples.take();
        if (batch.interrupted) {
            buttons.discard_partial(batch.latest.levels, touch);
            gestures.reset();
            menu.cancel_press();
        }
        bool ignore_touch = batch.interrupted;
        for (size_t index = 0; index <= batch.count; ++index) {
            const bool last = index == batch.count;
            const auto& reading = last ? batch.latest : batch.changes[index];
            const auto actions = buttons.poll(reading.levels, touch, reading.at, menu.visible());
            ignore_touch |= actions.ignore_touch;
            if (actions.power_off) {
                finish_present();
                const auto saved = storage_ready
                    ? save_aquarium(storage, settings, ecosystem, app.local_minutes())
                    : ESP_ERR_INVALID_STATE;
                if (saved != ESP_OK) {
                    ESP_LOGW(tag, "PWR: aquarium save failed: %s", esp_err_to_name(saved));
                } else if (const auto result = board_init.power_off(); result != ESP_OK) {
                    ESP_LOGW(tag, "PWR: power off failed: %s", esp_err_to_name(result));
                }
            }
            if (actions.toggle_display) {
                gestures.reset();
                menu.cancel_press();
                const bool turn_on = buttons.screen_off();
                finish_present();
                const auto result = board.set_display_on(turn_on);
                if (result == ESP_OK) {
                    buttons.set_screen_off(!turn_on);
                    if (!turn_on) {
                        menu.close();
                    }
                    app.set_christmas_audio_enabled(turn_on);
                    brightness.reset();
                    full_refresh = true;
                    brightness_retry_at = present_retry_at = 0;
                    timings = {};
                    ESP_LOGI(tag, "PWR: display %s", turn_on ? "on" : "off");
                } else {
                    ESP_LOGW(tag, "PWR: setting display %s failed: %s", turn_on ? "on" : "off",
                             esp_err_to_name(result));
                }
            }
            if (actions.key_tap || actions.key_long) {
                const auto action = app.christmas_key(actions.key_tap, actions.key_long, reading.at);
                if (action == holo::MusicAction::LevelChanged && storage_ready) {
                    if (const auto result = storage.save_music_volume(holo::ChristmasMusic::instance().level());
                        result != ESP_OK) {
                        ESP_LOGW(tag, "Saving music volume failed: %s", esp_err_to_name(result));
                    }
                }
            }
            if (last && !ignore_touch) {
                app.poll_touch(touch);
            }
            if (menu.visible()) {
                buttons.block_feed();
            } else if (actions.feed != Buttons::FeedAction::None) {
                gestures.cancel_pending_tap();
                if (actions.feed == Buttons::FeedAction::TogglePrism) {
                    // Prism mode keeps long-press as its exit gesture; otherwise
                    // long-press BOOT switches between aquarium and Christmas tree.
                    if (settings.prism_enabled) {
                        app.toggle_prism(reading.at);
                    } else {
                        app.toggle_scene();
                        if (storage_ready) {
                            const auto result = storage.save_scene_mode(app.christmas_active() ? 1 : 0);
                            if (result != ESP_OK) {
                                ESP_LOGW(tag, "Saving scene mode failed: %s", esp_err_to_name(result));
                            }
                        }
                    }
                } else if (app.christmas_active()) {
                    if (actions.feed == Buttons::FeedAction::Knock) {
                        app.christmas_blizzard(1);
                    } else {
                        // Rotate the drop lane so Santa dashes across the tree
                        // even when the board is mounted under a prism cover.
                        static constexpr int burst_lanes[] = {54, 120, 186};
                        static unsigned burst_index = 0;
                        app.christmas_burst(burst_lanes[burst_index++ % 3]);
                    }
                } else {
                    const auto viewport = aquarium_viewport(profile, width, height, settings);
                    if (actions.feed == Buttons::FeedAction::Knock) {
                        ecosystem.cancel_pending_feed();
                        ecosystem.knock({viewport.x + viewport.w * 0.5f, viewport.y + viewport.h * 0.5f});
                    } else {
                        ecosystem.preview_feed(ecosystem.scattered_feed_point(viewport.y + viewport.h * 0.18f),
                                               reading.at + kMultiTapUs);
                    }
                }
            }
        }
#ifdef TT_WEB_CONSOLE
        if (const auto requested = menu.take_console_enabled()) {
            const auto result = storage.save_console_enabled(*requested);
            if (result == ESP_OK) {
                console_enabled = *requested;
            } else {
                ESP_LOGW(tag, "Saving web console switch failed: %s", esp_err_to_name(result));
            }
        }
        const bool console_online =
            app.update_console(console, console_enabled, provisioning.busy(), !buttons.screen_off(), now);
#endif
        if constexpr (active_board_profile.hardware.battery_supported) {
            if (!menu.visible()) {
                next_battery_sample = 0;
            } else if (now >= next_battery_sample) {
                menu.set_battery(board.read_battery());
                next_battery_sample = now + 2'000'000;
            }
        }
        const bool setup_completed = menu.take_language_setup_completed();
        if (setup_completed) {
            const auto result = storage.complete_language_setup(settings.language);
            if (result != ESP_OK) {
                ESP_LOGW(tag, "Failed to save language setup: %s", esp_err_to_name(result));
            }
        }
        const bool settings_changed = app.apply_settings() || setup_completed;
        app.confirm_feed();
        const uint8_t target_brightness = app.brightness();
        if (features.brightness && !buttons.screen_off() && brightness != target_brightness && now >= brightness_retry_at) {
            finish_present();
            const auto result = board.set_brightness(target_brightness);
            if (result == ESP_OK) {
                brightness = target_brightness;
            } else {
                ESP_LOGW(tag, "Setting brightness failed: %s", esp_err_to_name(result));
                brightness_retry_at = now + panel_retry_us;
            }
        }
        if (app.christmas_active()) {
            app.set_christmas_audio_enabled(!buttons.screen_off());
            app.set_christmas_dt(elapsed);
            app.set_christmas_tilt(board.read_tilt());
            // Knock the glass to summon a blizzard; music is controlled by KEY.
            if (board.read_prism_tap(!buttons.screen_off() && !menu.visible(), true)) {
                app.christmas_blizzard(1);
            }
        } else if (features.knock_feed &&
                   board.read_prism_tap(!buttons.screen_off() && !menu.visible(), settings.prism_enabled)) {
            ecosystem.preview_prism_feed(now);
        }
        const bool clock_visible = app.update_clock_layout();
        companion.poll(now, !buttons.screen_off() && !menu.visible(), ecosystem);
#ifdef TT_STRESS_TEST
        if (const auto command = companion.take_test_command()) {
            const Settings commanded_from = settings;
            probe.apply(*command, now, ecosystem, settings, menu, width, height, refill);
            settings.prism_enabled &= features.prism;
            if (commanded_from.prism_enabled != settings.prism_enabled ||
                commanded_from.prism_viewport_scale != settings.prism_viewport_scale) {
                app.refresh_viewport();
            }
        }
#endif
        app.step_ecosystem();

        if (!buttons.screen_off() && now >= present_retry_at) {
            app.prepare_display(clock_visible, elapsed, companion.error_until(), buttons.feed_hold_progress(now));
            auto& back = presenter.canvas();
            const int64_t draw_start = esp_timer_get_time();
#ifdef TT_WEB_CONSOLE
            const ConsoleFrame console_frame{console_online ? &console_preview : nullptr, presenter.pixels(),
                                             console_online ? &console : nullptr};
            app.draw(back, console_frame);
#else
            app.draw(back);
#endif
            const int64_t draw_end = esp_timer_get_time();
            finish_present();
            if (now >= present_retry_at) {
                presenter.submit(full_refresh, now, draw_start, draw_end);
                full_refresh = false;
                if (!presenter.asynchronous()) {
                    finish_present();
                }
            }
        }

        bool save_due = saves.update(now, ecosystem.urgent_revision(), settings_changed);
#ifdef TT_STRESS_TEST
        save_due = save_due && probe.allow_save(now);
#endif
        if (storage_ready && save_due) {
            const auto result = save_aquarium(storage, settings, ecosystem, app.local_minutes());
            if (result == ESP_OK) {
                if (saves.retrying()) {
                    ESP_LOGI(tag, "Aquarium save recovered");
                }
                saves.saved(now);
            } else {
                ESP_LOGW(tag, "Saving aquarium failed; retry in 30 s: %s", esp_err_to_name(result));
                saves.failed(esp_timer_get_time());
            }
        }

        if (timings.interval_sum >= FrameTimings::window_us) {
#ifdef TT_WEB_CONSOLE
            console_fps = timings.samples * 10'000'000ULL / timings.interval_sum;
            console_heap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
            console_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
#endif
            timings.report(ecosystem, menu.visible(), settings.prism_enabled);
#ifdef TT_STRESS_TEST
            probe.report(now);
#endif
        }
#ifdef TT_WEB_CONSOLE
        if (console_online) {
            console.publish(profile, ecosystem, console_version, settings, console_fps, console_heap,
                            console_psram, !buttons.screen_off() && !menu.visible(), network,
                            {app.known_minutes(), brightness});
        }
        console_http.update(console_online, now, console, console_preview);
#endif
        deadline += frame_us;
        wait_for_frame(deadline);
        if (esp_timer_get_time() - deadline > frame_us) {
            deadline = esp_timer_get_time();
        }
    }
}

}
}

extern "C" void app_main()
{
    tt::run();
}
