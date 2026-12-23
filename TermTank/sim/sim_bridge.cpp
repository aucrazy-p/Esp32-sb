#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "app/app_frame.h"
#include "app/save_schedule.h"
#include "board_registry.generated.h"
#include "control_api.h"
#include "bsp/board_hal.h"
#include "bsp/motion_tap.h"
#include "core/features.h"
#include "render/aquarium.h"
#include "render/creatures.h"
#include "sys/net_ntp.h"
#include "sys/provisioning.h"
#include "sys/usb_companion.h"
#include "sys/web_console.h"
#include "sys/web_console_preview.h"
#include "ui/control_shape.h"
#include "ui/gestures.h"
#include "ui/touch_menu.h"

namespace tt {

static_assert(std::ranges::all_of(sim_boards::entries, [](const auto& entry) {
    const auto& profile = *entry.profile;
    return profile.scene.seaweed_clusters <= weed_slot_capacity(profile);
}));

namespace {

constexpr std::string_view password_error_network = "ChinaNet-7A2F";

struct ScanFixture {
    std::string_view ssid;
    int8_t rssi;
    NetworkSecurity security = NetworkSecurity::Protected;
};

constexpr ScanFixture scan_fixture[] = {
    {"Studio", -50}, {"Office-IoT", -53}, {password_error_network, -60},
    {"Cafe_Guest", -65, NetworkSecurity::Open}, {"TP-LINK_3C10", -71},
    {"", -12}, {"Legacy-WEP", -32, NetworkSecurity::Wep}, {"Office-IoT", -77},
    {"Lab-18", -100}, {"Lab-17", -97}, {"Lab-16", -96}, {"Lab-15", -95},
    {"Lab-14", -94}, {"Lab-13", -93}, {"Lab-12", -92}, {"Lab-11", -91},
    {"Lab-10", -90}, {"Lab-09", -89}, {"Lab-08", -88}, {"Lab-07", -87},
    {"Lab-06", -86}, {"Lab-05", -85}, {"Lab-04", -84}, {"Lab-03", -83},
    {"Lab-02", -82}, {"Lab-01", -81},
};

bool persistent_wifi{};
bool empty_scan{};
bool wrong_password{};
bool wifi_available = true;
int64_t scan_at{};

esp_err_t store_sim_wifi(const std::array<char, 33>& ssid)
{
    nvs_handle_t handle;
    if (const auto result = nvs_open("sim_wifi", NVS_READWRITE, &handle); result != ESP_OK) {
        return result;
    }
    const auto result = nvs_set_blob(handle, "ssid", ssid.data(), ssid.size());
    const auto committed = result == ESP_OK ? nvs_commit(handle) : result;
    nvs_close(handle);
    return committed;
}

}

esp_err_t NetworkClock::connect(std::string_view ssid, std::string_view password, bool remember)
{
    if (!valid_credentials(ssid, password)) {
        return ESP_ERR_INVALID_ARG;
    }
    const std::string name(ssid);
    wrong_password = name == password_error_network && password != "aaaaaaaa";
    stop();
    std::copy(name.begin(), name.end(), ssid_.begin());
    persist_on_ip_ = remember;
    link_ = Link::Connecting;
    running_ = true;
    status_ = NetworkClockStatus::Connecting;
    return ESP_OK;
}

esp_err_t NetworkClock::connect_saved(bool)
{
    if (persistent_wifi) {
        saved_ssid_.fill(0);
        nvs_handle_t handle;
        if (nvs_open("sim_wifi", NVS_READONLY, &handle) == ESP_OK) {
            size_t size = saved_ssid_.size();
            if (nvs_get_blob(handle, "ssid", saved_ssid_.data(), &size) != ESP_OK || size != saved_ssid_.size()) {
                saved_ssid_.fill(0);
            }
            saved_ssid_.back() = 0;
            nvs_close(handle);
        }
    }
    if (!has_saved_network()) {
        stop();
        status_ = NetworkClockStatus::NoSavedNetwork;
        return ESP_ERR_NOT_FOUND;
    }
    return connect(saved_ssid(), saved_ssid() == password_error_network ? "aaaaaaaa" : "", false);
}

esp_err_t NetworkClock::forget_network()
{
    stop();
    saved_ssid_.fill(0);
    store_sim_wifi(saved_ssid_);
    scan_results_.clear();
    scan_status_ = NetworkScanStatus::Idle;
    status_ = NetworkClockStatus::NoSavedNetwork;
    return ESP_OK;
}

void NetworkClock::scan()
{
    if (scan_status_ != NetworkScanStatus::Scanning) {
        scan_results_.clear();
        scan_at = 0;
        scan_status_ = NetworkScanStatus::Scanning;
    }
}

void NetworkClock::stop()
{
    link_ = Link::Starting;
    ssid_.fill(0);
    ip_.fill(0);
    rssi_ = 0;
    persist_on_ip_ = false;
    configuration_accepted_ = false;
    running_ = false;
    synchronized_ = false;
    status_ = has_saved_network() ? NetworkClockStatus::Off : NetworkClockStatus::NoSavedNetwork;
    next_poll_us_ = 0;
    if (scan_status_ == NetworkScanStatus::Scanning) {
        scan_status_ = NetworkScanStatus::Idle;
    }
}

void NetworkClock::tick(int64_t now_us, bool time_sync_enabled)
{
    if (scan_status_ == NetworkScanStatus::Scanning) {
        if (scan_at == 0) {
            scan_at = now_us + 650'000;
        }
        if (now_us >= scan_at) {
            if (!empty_scan) {
                for (const auto& ap : scan_fixture) {
                    scan_results_.include(ap.ssid, ap.rssi, ap.security, online() ? ssid() : "");
                }
            }
            scan_status_ = NetworkScanStatus::Ready;
        }
    }

    if (link_ == Link::Connecting) {
        if (next_poll_us_ == 0) {
            next_poll_us_ = now_us + (std::string_view(ssid()) == "slow" ? 30'000'000 : 500'000);
        }
        if (now_us < next_poll_us_) {
            return;
        }
        if (std::string_view(ssid()) == "slow") {
            link_ = Link::Disconnected;
            status_ = NetworkClockStatus::Error;
            return;
        }
        if (wrong_password || !wifi_available || std::string_view(ssid()) == "5g") {
            link_ = wrong_password ? Link::AuthenticationFailed : Link::NetworkNotFound;
            status_ = wrong_password ? NetworkClockStatus::AuthenticationFailed : NetworkClockStatus::NetworkNotFound;
            return;
        }
        if (persist_on_ip_) {
            saved_ssid_ = ssid_;
            store_sim_wifi(saved_ssid_);
            persist_on_ip_ = false;
        }
        link_ = Link::Online;
        configuration_accepted_ = true;
        std::copy_n("192.168.1.23", 13, ip_.begin());
        rssi_ = -50;
        scan_results_.remove(ssid());
    }
    if (!online()) {
        return;
    }
    if (!time_sync_enabled) {
        synchronized_ = false;
        status_ = NetworkClockStatus::Connected;
    } else if (status_ == NetworkClockStatus::Syncing && now_us >= next_poll_us_) {
        synchronized_ = true;
        status_ = NetworkClockStatus::Synchronized;
    } else if (status_ != NetworkClockStatus::Syncing && !synchronized_) {
        status_ = NetworkClockStatus::Syncing;
        next_poll_us_ = now_us + 400'000;
    }
}

constexpr ProvisionQr kSimProvisionQr[]{
    ProvisionQr{{
        0x7f, 0x96, 0xc9, 0x3f, 0x88, 0xd8, 0x0a, 0x76, 0x45, 0x42, 0xdd, 0xae, 0x9d, 0xa4, 0xdb, 0x35,
        0xdf, 0x74, 0x83, 0x56, 0xa7, 0xe0, 0x5f, 0x55, 0xf5, 0x07, 0x68, 0x66, 0x00, 0x7d, 0x30, 0xcf,
        0xa7, 0xe2, 0x0e, 0xab, 0x9d, 0xa5, 0x9e, 0x8b, 0x02, 0x6c, 0xbe, 0xfc, 0x8c, 0x99, 0x78, 0x6c,
        0x74, 0x3b, 0x9b, 0x70, 0x3d, 0x25, 0x79, 0x80, 0x01, 0x11, 0x46, 0xcd, 0x87, 0x7a, 0x10, 0x43,
        0x6f, 0x85, 0x2b, 0x1e, 0x86, 0x5e, 0xec, 0x88, 0xd8, 0xf4, 0x00, 0x7f, 0x00, 0xd6, 0x33, 0xca,
        0x9f, 0x7f, 0x55, 0x09, 0x7a, 0xe9, 0x98, 0x5d, 0xdd, 0xf7, 0xa3, 0x6b, 0x47, 0x61, 0x77, 0x65,
        0x7f, 0xbf, 0x20, 0x07, 0x9a, 0xf5, 0x57, 0x80, 0x36, 0x00
    }, 29},
    ProvisionQr{{
        0x7f, 0xc6, 0xc9, 0x3f, 0xc8, 0xd5, 0x0a, 0x76, 0x4d, 0x42, 0xdd, 0xae, 0xd3, 0xa4, 0xdb, 0xd5,
        0xde, 0x74, 0x83, 0x4a, 0xa7, 0xe0, 0x5f, 0x55, 0xf5, 0x07, 0x58, 0x62, 0x00, 0x7d, 0xb4, 0xcf,
        0x87, 0x57, 0x0d, 0xab, 0x39, 0xc1, 0x9e, 0x8b, 0x91, 0xac, 0xbe, 0x4c, 0x95, 0x89, 0x78, 0x12,
        0x52, 0x3b, 0xdb, 0xf9, 0x7a, 0x25, 0x31, 0xc5, 0x05, 0x11, 0x60, 0x4c, 0x87, 0x3a, 0x15, 0x43,
        0x6f, 0xf5, 0x2f, 0x1e, 0x86, 0x8e, 0xa2, 0x88, 0xd8, 0x3e, 0x18, 0x7f, 0x00, 0xfa, 0x33, 0xca,
        0x1f, 0x7a, 0x55, 0x09, 0x2a, 0xed, 0x98, 0x5d, 0xc1, 0xf7, 0xa3, 0x6b, 0x41, 0x61, 0x77, 0x85,
        0x7b, 0xbf, 0x20, 0xa4, 0x9a, 0xf5, 0x17, 0x99, 0x36, 0x00
    }, 29},
    ProvisionQr{{
        0x7f, 0x91, 0xfd, 0x83, 0x76, 0x09, 0x76, 0x2d, 0xd2, 0xed, 0xca, 0xa0, 0xdb, 0xd5, 0x5e, 0x37,
        0x08, 0x9b, 0xe0, 0x5f, 0x55, 0x7f, 0x80, 0xfe, 0x00, 0xd6, 0x56, 0xf4, 0x37, 0x1d, 0x18, 0x3e,
        0xf1, 0x74, 0x2f, 0x80, 0xf8, 0x94, 0x5e, 0xd9, 0x5a, 0x72, 0xc2, 0x65, 0xb5, 0xd2, 0x76, 0xcd,
        0x55, 0x57, 0xd9, 0xf2, 0x3f, 0x00, 0x2a, 0xe2, 0xff, 0x65, 0x56, 0x0e, 0x52, 0x8d, 0xd9, 0x35,
        0xf7, 0xb1, 0x4b, 0x77, 0x4a, 0xd7, 0xe2, 0xcc, 0xa0, 0x98, 0x59, 0x7f, 0x38, 0x8f, 0x01
    }, 25}
};

class ProvisioningRadio {
public:
    void tick(Provisioning& portal, int64_t now)
    {
        portal.tick(now, true);
        bool closed = false;
        {
            const std::lock_guard lock(portal.mutex_);
            auto& session = portal.session_;
            if (session.state() == ProvisionState::Closing) {
                closed = true;
            } else if (session.state() == ProvisionState::Starting && portal.worker_started_) {
                auto& data = *portal.data_;
                const auto variant = opened_++ % 2;
                const std::string_view password = variant == 0 ? "K7M2Q9XD" : "V5W9G3PR";
                portal.view_.hotspot = provisioning_name(std::array<uint8_t, 6>{0, 0, 0, 0, 0x3f, 0x2a});
                std::copy(password.begin(), password.end(), data.password.begin());
                data.join_qr = kSimProvisionQr[variant];
                data.portal_qr = kSimProvisionQr[2];
                scan(portal);
                session.opened(now);
            } else if (session.state() != ProvisionState::Idle) {
                update(portal, now);
            }
        }
        if (closed) {
            scan_at_ = result_at_ = 0;
            portal.closed();
        }
    }

    void event(Provisioning& portal, int event, int64_t now)
    {
        const std::lock_guard lock(portal.mutex_);
        const auto state = portal.session_.state();
        if (state == ProvisionState::Idle || state == ProvisionState::Starting || state == ProvisionState::Closing) {
            return;
        }
        if (event == 1 || event == 2) {
            portal.session_.phones(event == 1, event == 1, now);
        } else if (event == 4 && state == ProvisionState::Connecting) {
            outcome_ = ProvisionFailure::None;
            finish_trial(portal, now);
        }
    }

private:
    static void scan(Provisioning& portal)
    {
        auto& results = portal.data_->networks;
        results.clear();
        if (!empty_scan) {
            for (const auto& ap : scan_fixture) {
                results.include(ap.ssid, ap.rssi, ap.security, portal.network_->saved_ssid_.data());
            }
        }
    }

    void update(Provisioning& portal, int64_t now)
    {
        auto& data = *portal.data_;
        if (data.refresh_pending) {
            data.refresh_pending = false;
            scan_at_ = now + 600'000;
        }
        if (scan_at_ && now >= scan_at_) {
            scan(portal);
            scan_at_ = 0;
            portal.view_.scanning = false;
        }
        if (portal.session_.state() != ProvisionState::Connecting) {
            return;
        }
        if (data.submit_pending) {
            data.submit_pending = false;
            const std::string_view ssid = portal.view_.target.data();
            outcome_ = ssid == password_error_network && std::string_view(data.pending_password.data()) != "aaaaaaaa"
                ? ProvisionFailure::Password : ssid == "5g" || ssid == "missing" || !wifi_available
                ? ProvisionFailure::NotFound : ProvisionFailure::None;
            wipe_provisioning_password(data.pending_password);
            result_at_ = now + (ssid == "slow" ? 30'000'000 : 3'200'000);
            revision_ = portal.trial_revision_;
        }
        if (result_at_ && revision_ == portal.trial_revision_) {
            portal.view_.associated = now >= result_at_ - 1'200'000 && outcome_ == ProvisionFailure::None;
            if (now >= result_at_) {
                finish_trial(portal, now);
            }
        }
    }

    void finish_trial(Provisioning& portal, int64_t now)
    {
        result_at_ = 0;
        if (outcome_ != ProvisionFailure::None) {
            portal.session_.failed(outcome_, now);
            return;
        }
        if (!portal.session_.connected(now)) {
            return;
        }
        auto& network = *portal.network_;
        network.saved_ssid_ = network.ssid_ = portal.view_.target;
        network.ip_.fill(0);
        std::copy_n("192.168.1.23", 13, network.ip_.begin());
        network.link_ = NetworkClock::Link::Online;
        network.rssi_ = -50;
        network.running_ = true;
        network.synchronized_ = false;
        network.configuration_accepted_ = true;
        network.status_ = NetworkClockStatus::Connected;
        if (persistent_wifi) {
            store_sim_wifi(network.saved_ssid_);
        }
        portal.view_.ip = network.ip_;
    }

    int64_t scan_at_{};
    int64_t result_at_{};
    unsigned opened_{};
    unsigned revision_{};
    ProvisionFailure outcome_{};
};

bool Provisioning::launch()
{
    return true;
}

namespace {

void console_random(void* data, size_t size)
{
    std::random_device random;
    auto bytes = std::span{static_cast<uint8_t*>(data), size};
    for (auto& byte : bytes) {
        byte = static_cast<uint8_t>(random());
    }
}
enum SimCapability : uint32_t {
    SimFeedKey = 1u << 0,
    SimSonar = 1u << 1,
    SimImu = 1u << 2,
    SimBrightness = 1u << 3,
};

constexpr size_t kFrameGuardPixels = 4096;
constexpr uint16_t kFrameGuardValue = 0xa5c3;

void seeded_console_random(void* data, size_t size);

struct SimulationControlOutput {
    SimControl* controls;
    int capacity;
    int count{};
};

void copy_control(void* context, const ControlDescription& description)
{
    auto& output = *static_cast<SimulationControlOutput*>(context);
    const int index = output.count++;
    if (index >= output.capacity) {
        return;
    }
    auto& control = output.controls[index];
    control = {};
    const auto copy = [](auto& buffer, std::string_view value) {
        if (!value.empty()) {
            std::memcpy(buffer, value.data(), std::min(value.size(), sizeof(buffer) - 1));
        }
    };
    const auto shape = [](ControlShape value) -> SimControlShape {
        return {value.area.x, value.area.y, value.area.w, value.area.h, value.radius};
    };
    copy(control.id, description.id);
    copy(control.label, description.label);
    control.draw = shape(description.geometry.draw);
    control.hit = shape(description.geometry.hit);
    if (description.geometry.clip) {
        control.clip = shape({*description.geometry.clip, 0});
        control.clipped = true;
    }
    control.visible = description.visible;
    control.enabled = description.enabled;
    control.landmark = description.landmark;
}

struct SimMeta {
    int32_t width;
    int32_t height;
    int32_t shape;
    int32_t board_type;
    int32_t fish_count;
    int32_t fish_cap;
    int32_t weed_count;
    int32_t weed_max_pct;
    uint32_t points;
    int32_t menu_open;
    int32_t prism_enabled;
    int32_t clock_enabled;
    int32_t brightness;
    int32_t theme;
    int32_t hot_x;
    int32_t hot_y;
    int32_t hot_w;
    int32_t hot_h;
};

struct Simulator;
Simulator& sim();

struct Simulator {
    int board_type{};
    int width = 480;
    int height = 480;
    Settings settings{};
    Ecosystem ecosystem{};
    WebConsole console{};
    bool console_enabled = true;
    ConsolePreview preview{};
    Storage storage{};
    SaveSchedule saves;
    bool storage_ready{};
    int64_t console_time_offset{};

    int64_t console_now() const
    {
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        return std::chrono::duration_cast<std::chrono::microseconds>(now).count() + console_time_offset;
    }
    UsbCompanion companion{};
    TouchMenu menu{};
    unsigned battery_preset{};
    Gestures gestures{};
    BoardHal board;
    TouchSample touch_sample{};
    TopTapDetector imu_tap{};
    std::optional<Acceleration> imu_impulse;
    AquariumClock clock{0, 0};
    NetworkClock network{};
    Provisioning provisioning;
    ProvisioningRadio phone;
    int64_t phone_offset_us{};
    std::vector<uint16_t> guarded_pixels;
    uint16_t* pixels = nullptr;
    const uint16_t* presented_frame{};
    std::unique_ptr<Canvas> canvas;
    std::vector<uint16_t> inspection_pixels;
    std::unique_ptr<Canvas> inspection_canvas;
    std::optional<uint32_t> fixed_seed;
    uint32_t disabled_capabilities{};
    std::optional<BoardProfile> test_profile;
    Features features{};
    std::minstd_rand console_entropy;
    int64_t now_us = 0;
    uint8_t brightness = kStandardBrightness;
    std::optional<AppFrame> app;

    const BoardProfile& profile() const
    {
        return test_profile ? *test_profile : *sim_boards::entries[board_type].profile;
    }

    void init(int type)
    {
        app.reset();
        provisioning.close();
        phone.tick(provisioning, now_us + phone_offset_us);
        phone_offset_us = 0;
        board_type = type;
        test_profile.reset();
        if (disabled_capabilities) {
            test_profile.emplace(profile());
            if (disabled_capabilities & SimFeedKey) {
                test_profile->hardware.feed_key_label = nullptr;
            }
            if (disabled_capabilities & SimSonar) {
                test_profile->scene.show_sonar_ring = false;
            }
            if (disabled_capabilities & SimBrightness) {
                test_profile->hardware.brightness_control = BrightnessControl::None;
            }
        }
        const auto& p = profile();
        const auto board_init = board.init();
        const auto display = board.dimensions();
        features = features_for(p, board_init.caps);
        width = display.width;
        height = display.height;
        const size_t frame_pixels = static_cast<size_t>(width) * height;
        guarded_pixels.assign(frame_pixels + 2 * kFrameGuardPixels, kFrameGuardValue);
        pixels = guarded_pixels.data() + kFrameGuardPixels;
        std::fill_n(pixels, frame_pixels, uint16_t{0});
        canvas = std::make_unique<Canvas>(pixels, width, height);
        inspection_canvas.reset();

        settings = default_settings_for(p);
        if (fixed_seed) {
            settings.clock_minutes = static_cast<uint16_t>(*fixed_seed % (24 * 60));
        } else {
            std::time_t raw = std::time(nullptr);
            std::tm local_tm{};
            if (localtime_r(&raw, &local_tm)) {
                settings.clock_minutes = static_cast<uint16_t>(local_tm.tm_hour * 60 + local_tm.tm_min);
            }
        }

        EcosystemSave saved{};
        persistent_wifi = sim_nvs_use_board(p.hardware.firmware_slug);
        const bool storage_handle_ready = persistent_wifi && storage.init() == ESP_OK;
        const auto load_status = storage_handle_ready ? storage.load(p, features, settings, saved) : ESP_FAIL;
        console_time_offset = 0;
        console_entropy.seed(fixed_seed.value_or(1));
        const auto save_tokens = [](void* context, const ConsoleTokens& tokens) {
            return !context || static_cast<Storage*>(context)->save_console_tokens(tokens) == ESP_OK;
        };
        console.init(fixed_seed ? seeded_console_random : console_random, storage_handle_ready ? &storage : nullptr,
                     save_tokens, features, storage_handle_ready ? storage.load_console_tokens() : ConsoleTokens{});
        console_enabled = !storage_handle_ready || storage.load_console_enabled();
        menu = {};
        battery_preset = 0;
        menu.set_features(features);
        if (storage_handle_ready && storage.needs_language_setup()) {
            menu.begin_language_setup();
        }
        menu.set_provisioning(provisioning);
        menu.set_console_status(console_enabled, console.paired_count());
        companion = {};
        gestures.reset();
        empty_scan = false;
        wifi_available = true;
        if (!persistent_wifi) {
            network.forget_network();
        }
        network.connect_saved();
        now_us = 0;
        clock = AquariumClock{settings.clock_minutes, now_us};
        const auto vp = aquarium_viewport(p, width, height, settings);
        const auto cell = aquarium_cell(p, width, height);
        const bool restored = ecosystem.init(p, aquarium_coordinates(vp), fixed_seed ? *fixed_seed : std::random_device{}(),
                                              load_status == ESP_OK ? &saved : nullptr,
                                              {static_cast<float>(cell.x), static_cast<float>(cell.y)});
        storage_ready = restored && (load_status == ESP_OK || load_status == ESP_ERR_NVS_NOT_FOUND);
        saves.reset(now_us, ecosystem.urgent_revision(), storage_ready && storage.loaded_legacy());
        app.emplace(p, features, width, height, settings, ecosystem, menu, gestures, clock, network, now_us);
        render(kLogicStep);
    }

    void restore_aquarium(const EcosystemSave& snapshot, uint32_t seed)
    {
        const auto& p = profile();
        const auto vp = aquarium_viewport(p, width, height, settings);
        const auto cell = aquarium_cell(p, width, height);
        ecosystem.init(p, aquarium_coordinates(vp), seed, &snapshot,
                       {static_cast<float>(cell.x), static_cast<float>(cell.y)});
        render(0.f);
    }

    void enable_console(bool enabled)
    {
        if (!persistent_wifi || storage.save_console_enabled(enabled) == ESP_OK) {
            console_enabled = enabled;
        }
    }

    void step(int64_t dt_us, TouchSample touch)
    {
        dt_us = std::clamp<int64_t>(dt_us, 1'000, 133'000);
        now_us += dt_us;
        const float elapsed = static_cast<float>(dt_us) * 1.e-6f;

        phone.tick(provisioning, now_us + phone_offset_us);
        if (!provisioning.busy()) {
            network.tick(now_us, settings.ntp_enabled);
        }
        app->begin(now_us, elapsed);
        if (app->christmas_active()) {
            app->set_christmas_dt(elapsed);
        }
        touch_sample = touch;
        app->poll_touch(features.touch ? board.read_touch() : TouchSample{});
        if (const auto requested = menu.take_console_enabled()) {
            enable_console(*requested);
        }
        app->update_console(console, console_enabled, provisioning.busy(), true, console_now());
        const bool setup_completed = menu.take_language_setup_completed();
        if (setup_completed) {
            storage.complete_language_setup(settings.language);
        }
        const bool settings_changed = app->apply_settings() || setup_completed;
        app->update_clock_layout();
        app->confirm_feed();
        companion.update(now_us, !menu.visible(), ecosystem);
        app->step_ecosystem();
        if (storage_ready && saves.update(now_us, ecosystem.urgent_revision(), settings_changed)) {
            auto stored_settings = settings;
            stored_settings.clock_minutes = static_cast<uint16_t>(app->local_minutes());
            if (storage.save(stored_settings, ecosystem.save()) == ESP_OK) {
                saves.saved(now_us);
            } else {
                saves.failed(now_us);
            }
        }
        render(elapsed);
    }

    bool frame_guard_intact() const
    {
        const auto intact = [](auto first, auto last) {
            return std::all_of(first, last, [](uint16_t v) { return v == kFrameGuardValue; });
        };
        const auto frame_end = guarded_pixels.begin() + kFrameGuardPixels + static_cast<ptrdiff_t>(width) * height;
        return intact(guarded_pixels.begin(), guarded_pixels.begin() + kFrameGuardPixels) &&
               intact(frame_end, guarded_pixels.end());
    }

    void render(float elapsed)
    {
        app->refresh_display_clock();
        const auto target_brightness = app->brightness();
        if (features.brightness) {
            board.set_brightness(target_brightness);
        }
        const bool clock_visible = app->update_clock_layout();
        app->prepare_display(clock_visible, elapsed, companion.error_until());
        ConsoleFrame console_frame;
        if (console.available()) {
            console_frame = {&preview, pixels, &console, [] { return sim().console_now(); }};
        }
        app->draw(*canvas, console_frame);
        board.present(pixels);
        if (console.available()) {
            console.publish(profile(), ecosystem, TT_SIM_VERSION, settings, 500, 0, 0, !menu.visible(), network,
                            {app->known_minutes(), brightness}, true);
        }
    }
};

Simulator& sim()
{
    static Simulator instance;
    return instance;
}

void seeded_console_random(void* data, size_t size)
{
    auto& entropy = sim().console_entropy;
    const auto bytes = std::span{static_cast<uint8_t*>(data), size};
    std::ranges::generate(bytes, [&] { return static_cast<uint8_t>(entropy()); });
    if constexpr (std::endian::native == std::endian::big) {
        std::ranges::reverse(bytes);
    }
}

}

BoardInitResult BoardHal::init()
{
    auto& state = sim();
    state.touch_sample = {};
    state.imu_tap = {};
    state.imu_impulse.reset();
    state.brightness = kStandardBrightness;
    state.presented_frame = nullptr;
    auto caps = simulated_caps_for(state.profile().hardware);
    if (state.disabled_capabilities & SimImu) {
        caps.imu = false;
    }
    return {ESP_OK, caps};
}

BoardDimensions BoardHal::dimensions() const
{
    const auto& hardware = sim().profile().hardware;
    return {hardware.width(), hardware.height()};
}

TouchSample BoardHal::read_touch()
{
    return std::exchange(sim().touch_sample, TouchSample{});
}

ButtonSample BoardHal::read_buttons()
{
    return {};
}

bool BoardHal::read_prism_tap(bool visible, bool prism)
{
    auto& state = sim();
    const auto impulse = std::exchange(state.imu_impulse, std::nullopt);
    if (!visible || !prism || !impulse) {
        return false;
    }
    const auto now = std::max<int64_t>(1, state.now_us);
    const auto& hardware = state.profile().hardware;
    state.imu_tap.reset_sample();
    state.imu_tap.sample(hardware, {0.f, 0.f, 1.f}, now - 4'000);
    return state.imu_tap.sample(hardware, *impulse, now);
}

float BoardHal::read_tilt()
{
    return 0.f;
}

esp_err_t BoardHal::present(const uint16_t* pixels, const Canvas*)
{
    sim().presented_frame = pixels;
    return ESP_OK;
}

esp_err_t BoardHal::set_brightness(uint8_t percent)
{
    sim().brightness = percent;
    return ESP_OK;
}

esp_err_t BoardHal::set_display_on(bool)
{
    return ESP_ERR_NOT_SUPPORTED;
}

WebConsole& sim_console()
{
    return sim().console;
}

}

extern "C" {

int sim_provision_request(const char* method, const char* uri, const char* body, size_t length,
                          char* output, size_t capacity)
{
    auto& s = tt::sim();
    const auto now = s.now_us + s.phone_offset_us;
    if (std::string_view(method) == "GET" && std::string_view(uri) == "/") {
        s.phone.event(s.provisioning, 1, now);
        return s.provisioning.page_opened(now) ? 200 : 503;
    }
    const auto result = s.provisioning.request(method, uri, {body, length}, now);
    if (result.body.size() >= capacity) {
        return 500;
    }
    std::copy(result.body.begin(), result.body.end(), output);
    output[result.body.size()] = '\0';
    return result.status;
}

void sim_provision_event(int event)
{
    auto& s = tt::sim();
    if (event == 3) {
        s.phone_offset_us += 15 * 60 * 1'000'000LL;
    } else if (event == 4) {
        s.phone_offset_us += 30 * 60 * 1'000'000LL;
    }
    s.phone.event(s.provisioning, event, s.now_us + s.phone_offset_us);
}

void sim_provision_meta(int* output)
{
    const auto& portal = tt::sim().provisioning;
    const auto view = portal.view(false);
    output[0] = static_cast<int>(view.state);
    output[1] = static_cast<int>(view.reason);
    output[2] = static_cast<int>(view.phones);
    output[3] = portal.busy();
}

int sim_render_specimen(int theme, int species, int width, int height, uint16_t* output)
{
    if (theme < 0 || theme >= THEME_COUNT || species < 0 || species >= SPECIES_COUNT || width <= 0 || height <= 0) {
        return 0;
    }
    const auto& palette = TT_THEMES[theme];
    const auto& definition = TT_SPECIES[species];
    tt::Canvas canvas(output, width, height);
    canvas.clear(0);
    const tt::CreatureColors colors{
        .body = palette.slots[definition.color_slot],
        .accent = palette.slots[definition.accent_slot],
        .detail = palette.hud_text,
        .eye = palette.hud_text,
        .sand = palette.sand_color,
    };
    tt::draw_specimen(canvas, {0, 0, width, height}, definition.id, colors, tt::FontFace::EcoLarge, 1.0f, true);
    return 1;
}

int sim_console_request(const char* method, const char* path, const char* body, size_t body_size,
                        const char* token, char* output, size_t output_size)
{
    auto& console = tt::sim_console();
    auto response = console.request({method, path, {body, body_size}, token});
    if (response.ticket) {
        response = console.wait(response.ticket);
    }
    if (response.body.size() >= output_size) {
        return 500;
    }
    response.body.copy(output, response.body.size());
    output[response.body.size()] = '\0';
    return response.status;
}

void sim_configure_storage(const char* directory)
{
    sim_nvs_configure(directory);
}

int sim_start_pairing()
{
    auto& s = tt::sim();
    const auto response = s.console.request({"POST", "/api/pair/start", "{}", {}});
    if (!response.ticket) {
        return response.status;
    }
    s.step(20'000, {});
    return s.console.wait(response.ticket).status;
}

void sim_console_meta(int* output)
{
    const auto& s = tt::sim();
    const auto code = s.console.pair_code(s.console_now());
    output[0] = s.console.available() && code ? static_cast<int>(*code) : -1;
    output[1] = s.settings.prism_mirror_h;
    output[2] = s.settings.prism_mirror_v;
    output[3] = s.settings.prism_viewport_scale;
    output[4] = std::ranges::count(s.ecosystem.particles(), tt::ParticleKind::Food, &tt::Particle::kind);
    output[5] = s.ecosystem.ripples().size();
}

bool sim_console_available()
{
    return tt::sim().console.available();
}

bool sim_console_preview_authorized(const char* token)
{
    return sim_console_available() && tt::sim().console.authorized(token);
}

int sim_console_preview_subscribe(const char* token)
{
    if (!sim_console_preview_authorized(token)) {
        return 401;
    }
    return tt::sim().preview.subscribe() ? 200 : 503;
}

void sim_console_preview_unsubscribe()
{
    tt::sim().preview.unsubscribe();
}

uint32_t sim_console_preview_frame(uint32_t after, char* metadata, uint8_t* payload, size_t* bytes)
{
    using Preview = tt::ConsolePreview;
    const auto frame = tt::sim().preview.copy_after(after,
        std::span<uint8_t, Preview::payload_bytes>(payload, Preview::payload_bytes));
    if (!frame) {
        return 0;
    }
    *bytes = frame->bytes;
    const auto json = Preview::format_metadata(*frame,
        std::span<char, Preview::metadata_bytes>(metadata, Preview::metadata_bytes));
    return json.empty() ? 0 : frame->sequence;
}

uint32_t sim_console_preview_count()
{
    return tt::sim().preview.produced();
}

void sim_console_expire_pairing()
{
    tt::sim().console_time_offset += 60'000'000;
}

int sim_board_count()
{
    return static_cast<int>(tt::sim_boards::entries.size());
}

bool sim_board_info(int index, tt::SimBoardInfo* out)
{
    if (!out || index < 0 || index >= sim_board_count()) {
        return false;
    }
    const auto& entry = tt::sim_boards::entries[index];
    const auto& hardware = entry.profile->hardware;
    *out = {entry.slug, hardware.model_name, hardware.display_name, hardware.vendor,
            hardware.width(), hardware.height(),
            static_cast<int32_t>(hardware.shape), static_cast<int32_t>(entry.profile->ui.menu_layout),
            hardware.width_mm, hardware.height_mm, entry.profile->scene.capacity_halves, hardware.battery_supported};
    return true;
}

int sim_controls(tt::SimControl* controls, int capacity, bool measure_text)
{
    using namespace tt;
    auto& state = sim();
    if (!state.canvas) {
        return 0;
    }
    SimulationControlOutput output{controls, controls ? std::max(0, capacity) : 0};
    const ControlInspection inspection(&output, copy_control, measure_text);
    const auto& profile = state.profile();
    if (state.menu.visible()) {
        if (!state.inspection_canvas) {
            state.inspection_pixels.resize(static_cast<size_t>(state.width) * state.height);
            state.inspection_canvas = std::make_unique<Canvas>(state.inspection_pixels.data(), state.width, state.height);
        }
        state.menu.draw(*state.inspection_canvas, profile, state.width, state.height, state.ecosystem, state.settings,
                        state.clock.known_minutes(state.now_us, state.settings.utc_offset_minutes), state.network);
    } else if (state.features.touch && !state.settings.prism_enabled) {
        const auto menu = aquarium_menu_hotzone(profile, state.width, state.height);
        describe_control({"aquarium.menu", {}, {{menu, 0}, {menu, 0}, {}}});
        if (state.settings.clock_enabled && !state.clock.known()) {
            const auto clock = aquarium_clock_hotzone(profile, state.width, state.height);
            describe_control({"aquarium.clock", {}, {{clock, 0}, {clock, 0}, {}}});
        }
        const PixelRect screen{0, 0, state.width, state.height};
        describe_control({"aquarium.water", {}, {{screen, 0}, {screen, 0}, {}}, true, false, true});
    }
    return output.count;
}

void sim_init(int board_type)
{
    tt::sim().init(std::clamp(board_type, 0, sim_board_count() - 1));
}

void sim_disable_capabilities_for_test(uint32_t disabled)
{
    tt::sim().disabled_capabilities = disabled;
}

void sim_reset()
{
    auto& s = tt::sim();
    s.init(s.board_type);
}

void sim_step(int dt_us, int pressed, int x, int y)
{
    tt::sim().step(dt_us, {pressed == 1, x, y, pressed == 0 && x >= 0 && y >= 0, pressed == 2});
}

void sim_usb_companion(const char* bytes, size_t size)
{
    auto& s = tt::sim();
    s.companion.ingest({bytes, size}, s.now_us, !s.menu.visible(), s.ecosystem);
    s.companion.update(s.now_us, !s.menu.visible(), s.ecosystem);
    s.render(0.f);
}

const uint16_t* sim_framebuffer()
{
    return tt::sim().presented_frame;
}

void sim_set_seed(uint32_t seed)
{
    auto& s = tt::sim();
    s.fixed_seed = seed ? std::optional{seed} : std::nullopt;
}

int sim_frame_guard_intact()
{
    return tt::sim().frame_guard_intact() ? 1 : 0;
}

void sim_fill_tank(uint32_t seed)
{
    auto& s = tt::sim();
    auto unlocked = s.ecosystem.save();
    unlocked.unlocked_mask = static_cast<uint16_t>((1u << SPECIES_COUNT) - 1);
    s.restore_aquarium(unlocked, seed);
    std::minstd_rand pick(seed | 1u);
    for (int misses = 0; misses < 4 * SPECIES_COUNT;) {
        const auto species = static_cast<SpeciesId>(pick() % SPECIES_COUNT);
        misses = s.ecosystem.add_fish(species) ? 0 : misses + 1;
    }
    while (s.ecosystem.add_weed()) {
    }
    auto grown = s.ecosystem.save();
    for (uint8_t i = 0; i < grown.weed_count; ++i) {
        grown.weed_heights[i] = tt::kMaximumWeedHeight;
    }
    s.restore_aquarium(grown, seed);
}

void sim_get_meta(tt::SimMeta* out)
{
    if (!out) {
        return;
    }
    const auto& s = tt::sim();
    const auto& p = s.profile();
    const auto hotzone = tt::aquarium_menu_hotzone(p, s.width, s.height);

    out->width = s.width;
    out->height = s.height;
    out->shape = static_cast<int32_t>(p.hardware.shape);
    out->board_type = static_cast<int32_t>(s.board_type);
    out->fish_count = static_cast<int32_t>(s.ecosystem.fish().size());
    out->fish_cap = static_cast<int32_t>(p.scene.max_fish_cap);
    out->weed_count = static_cast<int32_t>(s.ecosystem.weeds().size());
    out->weed_max_pct = static_cast<int32_t>(std::lround(s.ecosystem.weed_density() * 100.f));
    out->points = s.ecosystem.points();
    out->menu_open = s.menu.visible() ? 1 : 0;
    out->prism_enabled = s.settings.prism_enabled ? 1 : 0;
    out->clock_enabled = s.settings.clock_enabled ? 1 : 0;
    out->brightness = s.brightness;
    out->theme = s.settings.theme;
    out->hot_x = hotzone.x;
    out->hot_y = hotzone.y;
    out->hot_w = hotzone.w;
    out->hot_h = hotzone.h;
}

struct SimNetworkMeta {
    int32_t page;
    int32_t status;
    int32_t scan;
    int32_t access_points;
    int32_t online;
    int32_t ntp;
    int32_t synchronized;
    int32_t console_enabled;
    int32_t console_online;
    int32_t paired;
    char ssid[33];
};

void sim_network_meta(SimNetworkMeta* out)
{
    const auto& s = tt::sim();
    *out = {
        static_cast<int32_t>(s.menu.network_page()),
        static_cast<int32_t>(s.network.status()),
        static_cast<int32_t>(s.network.scan_status()),
        static_cast<int32_t>(s.network.access_points().size()),
        s.network.online(), s.settings.ntp_enabled, s.network.synchronized(), s.console_enabled,
        s.console.available(), static_cast<int32_t>(s.console.paired_count()), {},
    };
    std::ranges::copy(std::string_view(s.network.saved_ssid()), out->ssid);
}

void sim_network_event(int event)
{
    auto& s = tt::sim();
    switch (event) {
    case 0:
    case 1:
        tt::empty_scan = event == 1;
        s.network.scan();
        break;
    case 2:
    case 3:
        tt::wifi_available = event == 3;
        s.network.connect_saved();
        break;
    case 4:
        s.network.connect("Studio", "", true);
        s.network.forget_network();
        break;
    case 5:
        if (!s.network.has_saved_network()) {
            s.network.connect("Studio", "", true);
        }
        for (int i = 0; i < 6; ++i) {
            s.step(125'000, {});
        }
        break;
    case 6:
        s.enable_console(!s.console_enabled);
        s.step(20'000, {});
        break;
    }
}

void sim_imu_tap(float x, float y, float z)
{
    auto& s = tt::sim();
    if (!s.features.knock_feed || !s.settings.prism_enabled || s.menu.visible()) {
        return;
    }
    s.imu_impulse = tt::Acceleration{x, y, 1.f + z};
    if (s.board.read_prism_tap(!s.menu.visible(), s.settings.prism_enabled)) {
        s.ecosystem.preview_prism_feed(std::max<int64_t>(1, s.now_us));
    }
    s.render(0.f);
}

void sim_add_points(uint32_t points)
{
    auto& s = tt::sim();
    auto snap = s.ecosystem.save();
    snap.points += points;
    s.restore_aquarium(snap, static_cast<uint32_t>(s.now_us ^ 0x51a7u));
}

void sim_grow_weeds()
{
    auto& s = tt::sim();
    auto snap = s.ecosystem.save();
    for (uint8_t i = 0; i < snap.weed_count; ++i) {
        snap.weed_heights[i] = std::max(snap.weed_heights[i], 0.65f);
    }
    s.restore_aquarium(snap, static_cast<uint32_t>(s.now_us ^ 0x92f1u));
}

void sim_menu_fixture()
{
    auto& s = tt::sim();
    auto snapshot = s.ecosystem.save();
    snapshot.unlocked_mask = static_cast<uint16_t>((1u << SPECIES_COUNT) - 1);
    constexpr uint32_t release_confirmation_age = 24 * 60 * 60;
    for (uint8_t i = 0; i < snapshot.fish_count; ++i) {
        auto& fish = snapshot.fish[i];
        fish.age_seconds = std::max(fish.age_seconds, release_confirmation_age);
    }
    s.restore_aquarium(snapshot, 71);
}

void sim_cycle_battery()
{
    auto& s = tt::sim();
    const auto& hardware = s.profile().hardware;
    if (!hardware.battery_supported) {
        return;
    }
    const bool estimated = !hardware.is_amoled;
    const std::optional<tt::BatteryStatus> presets[]{
        std::nullopt, tt::BatteryStatus{80, false, estimated}, tt::BatteryStatus{20, false, estimated},
        tt::BatteryStatus{40, true, estimated}, tt::BatteryStatus{100, false, estimated},
    };
    s.battery_preset = (s.battery_preset + 1) % std::size(presets);
    if (hardware.battery_voltage_only && presets[s.battery_preset] && presets[s.battery_preset]->charging) {
        ++s.battery_preset;
    }
    s.menu.set_battery(presets[s.battery_preset]);
    s.render(0.f);
}

void sim_toggle_menu()
{
    auto& s = tt::sim();
    if (s.menu.visible()) {
        s.menu.close();
    } else {
        s.menu.open();
    }
    s.render(0.f);
}

void sim_toggle_clock()
{
    auto& s = tt::sim();
    s.settings.clock_enabled = !s.settings.clock_enabled;
    s.render(0.f);
}

void sim_toggle_prism()
{
    auto& s = tt::sim();
    if (!s.features.prism) {
        return;
    }
    s.app->toggle_prism(s.now_us);
    s.app->refresh_viewport();
    s.render(0.f);
}

void sim_toggle_scene()
{
    auto& s = tt::sim();
    s.app->toggle_scene();
    s.app->set_christmas_dt(1.f / 30.f);
    s.render(0.f);
}

void sim_christmas_burst(int x)
{
    auto& s = tt::sim();
    s.app->christmas_knock(s.now_us, x, 1);
    s.render(0.f);
}

void sim_christmas_knock(int count)
{
    auto& s = tt::sim();
    for (int i = 0; i < count; ++i) {
        s.app->christmas_knock(s.now_us + i * 200000, 120, 1);
    }
    s.render(0.f);
}

void sim_announce_hour()
{
    tt::sim().ecosystem.announce_hour();
}

void sim_fast_forward(int seconds)
{
    auto& s = tt::sim();
    const int duration = std::clamp(seconds, 1, 7200);
    s.gestures.cancel_pending_tap();
    s.ecosystem.confirm_feed_if_due(s.now_us + duration * 1'000'000LL);
    const int steps = duration * tt::kLogicHz;
    for (int i = 0; i < steps; ++i) {
        s.ecosystem.step(tt::kLogicStep);
    }
    s.render(0.f);
}


int sim_stock_fish(int species)
{
    if (species < 0 || species >= SPECIES_COUNT) {
        return -1;
    }
    return static_cast<int>(tt::sim().ecosystem.stock_fish(static_cast<SpeciesId>(species)));
}

int sim_release_fish(int species)
{
    auto& ecosystem = tt::sim().ecosystem;
    const auto* fish = species >= 0 && species < SPECIES_COUNT ?
                       ecosystem.newest_fish(static_cast<SpeciesId>(species)) : nullptr;
    return fish && ecosystem.depart_fish(fish - ecosystem.fish().data());
}

void sim_transit_probe(float* output)
{
    const auto& ecosystem = tt::sim().ecosystem;
    const auto water = ecosystem.water_bounds();
    const auto fish = ecosystem.fish();
    const auto departing = ecosystem.departing();
    output[0] = water.x;
    output[1] = water.y;
    output[2] = water.w;
    output[3] = water.h;
    output[4] = static_cast<float>(fish.size());
    output[5] = static_cast<float>(departing.size());
    output[6] = fish.empty() ? 0.0f : fish.back().position.x;
    output[7] = !fish.empty() && fish.back().arriving() ? 1.0f : 0.0f;
    output[8] = departing.empty() ? 0.0f : departing.front().position.x;
}

}
