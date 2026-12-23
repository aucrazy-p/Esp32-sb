#include "storage_nvs.h"

#include <algorithm>
#include <type_traits>

#include "nvs_flash.h"

namespace tt {
namespace {

constexpr uint32_t save_magic = 0x54544b31;
constexpr uint16_t save_version = 6;
constexpr uint16_t previous_save_version = 5;
constexpr char console_tokens_key[] = "console_tokens";
constexpr char console_enabled_key[] = "console_enabled";
constexpr char scene_mode_key[] = "scene_mode";
constexpr char music_volume_key[] = "music_volume_v2";
constexpr char save_key[] = "aquarium_v6";
constexpr char previous_save_key[] = "aquarium_v5";
constexpr char legacy_save_key[] = "aquarium";
constexpr size_t legacy_fish_slots = 10;

struct LegacyEcosystemSave {
    std::array<FishSave, legacy_fish_slots> fish{};
    std::array<float, 7> weed_heights{};
    uint32_t points{};
    uint32_t running_seconds{};
    uint32_t seconds_since_feed{};
    uint16_t unlocked_mask{};
    uint8_t fish_count{};
    uint8_t weed_count{};
};

struct EcosystemSaveV3 {
    std::array<FishSave, legacy_fish_slots> fish{};
    std::array<float, 12> weed_heights{};
    std::array<float, 3> prism_weed_heights{};
    uint32_t points{};
    uint32_t running_seconds{};
    uint32_t seconds_since_feed{};
    uint32_t local_day{};
    uint32_t today_feed_count{};
    uint16_t unlocked_mask{};
    uint8_t fish_count{};
    uint8_t weed_count{};
    uint8_t prism_weed_count{};
};

struct EcosystemSaveV4 {
    std::array<FishSave, legacy_fish_slots> fish{};
    std::array<float, 12> weed_heights{};
    std::array<float, 3> prism_weed_heights{};
    uint32_t points{};
    uint32_t running_seconds{};
    uint32_t seconds_since_feed{};
    uint32_t local_day{};
    uint32_t today_feed_count{};
    uint16_t unlocked_mask{};
    uint8_t fish_count{};
    uint8_t weed_count{};
    uint8_t prism_weed_count{};
    std::array<uint8_t, 12> weed_traits{};
    std::array<uint8_t, 3> prism_weed_traits{};
    uint8_t has_weed_traits{};
};

struct SnapshotHeader {
    uint32_t magic = save_magic;
    uint16_t version = save_version;
    uint8_t theme{};
    uint8_t prism_scale = 100;
    uint8_t flags{};
    int8_t utc_half_hours = 16;
    uint16_t clock_minutes = 12 * 60;
};

template <typename State>
struct Snapshot {
    SnapshotHeader header{};
    State ecosystem{};
};

struct CurrentSnapshot {
    SnapshotHeader header{};
    uint8_t brightness_level{};
    uint8_t prism_brightness_level{};
    EcosystemSave ecosystem{};
};

using LegacySnapshot = Snapshot<LegacyEcosystemSave>;
using SnapshotV3 = Snapshot<EcosystemSaveV3>;
using SnapshotV4 = Snapshot<EcosystemSaveV4>;
static_assert(std::is_trivially_copyable_v<LegacySnapshot>);
static_assert(std::is_trivially_copyable_v<SnapshotV3>);
static_assert(std::is_trivially_copyable_v<SnapshotV4>);
static_assert(std::is_trivially_copyable_v<CurrentSnapshot>);
static_assert(sizeof(LegacySnapshot) < sizeof(SnapshotV3));
static_assert(sizeof(SnapshotV3) < sizeof(SnapshotV4));
static_assert(sizeof(SnapshotV4) < sizeof(CurrentSnapshot));

constexpr uint8_t enabled = 1;
constexpr uint8_t horizontal = 2;
constexpr uint8_t vertical = 4;
constexpr uint8_t sonar_off = 8;
constexpr uint8_t clock_on = 16;
constexpr uint8_t ntp_on = 32;
constexpr uint8_t smart_night_off = 64;
// The v6 header stores whole half-hours. Bit 7 adds 15 minutes to the signed base.
constexpr uint8_t extra_quarter_hour = 128;
constexpr char language_key[] = "language";
constexpr char language_done_key[] = "language_done";

template <typename State>
EcosystemSave migrate(const State& previous)
{
    EcosystemSave current{};
    std::copy(previous.fish.begin(), previous.fish.end(), current.fish.begin());
    std::copy(previous.weed_heights.begin(), previous.weed_heights.end(), current.weed_heights.begin());
    current.points = previous.points;
    current.running_seconds = previous.running_seconds;
    current.seconds_since_feed = previous.seconds_since_feed;
    current.unlocked_mask = previous.unlocked_mask;
    current.fish_count = previous.fish_count;
    current.weed_count = previous.weed_count;
    if constexpr (!std::is_same_v<State, LegacyEcosystemSave>) {
        current.prism_weed_heights = previous.prism_weed_heights;
        current.local_day = previous.local_day;
        current.today_feed_count = previous.today_feed_count;
        current.prism_weed_count = previous.prism_weed_count;
    }
    if constexpr (std::is_same_v<State, EcosystemSaveV4>) {
        current.weed_traits = previous.weed_traits;
        current.prism_weed_traits = previous.prism_weed_traits;
        current.has_weed_traits = previous.has_weed_traits;
    }
    return current;
}

esp_err_t snapshot_size(nvs_handle_t handle, const char* key, size_t& size)
{
    const esp_err_t result = nvs_get_blob(handle, key, nullptr, &size);
    if (result != ESP_ERR_NVS_NOT_FOUND) {
        return result;
    }
    nvs_type_t type{};
    const esp_err_t key_status = nvs_find_key(handle, key, &type);
    if (key_status == ESP_OK) {
        return type == NVS_TYPE_BLOB ? ESP_ERR_NVS_INVALID_STATE : ESP_ERR_NVS_TYPE_MISMATCH;
    }
    return key_status;
}

template <typename Data, uint16_t MinVersion, uint16_t MaxVersion = MinVersion>
esp_err_t load_snapshot(nvs_handle_t handle, const char* key, const BoardProfile& profile,
                        Settings& settings, EcosystemSave& ecosystem)
{
    Data data{};
    size_t size = sizeof(data);
    const esp_err_t result = nvs_get_blob(handle, key, &data, &size);
    if (result != ESP_OK) {
        return result == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NVS_INVALID_STATE : result;
    }
    const auto& header = data.header;
    const auto& saved = data.ecosystem;
    if (size != sizeof(data) || header.magic != save_magic || header.version < MinVersion || header.version > MaxVersion ||
        header.theme >= THEME_COUNT || header.prism_scale < 70 || header.prism_scale > 100 ||
        saved.fish_count > saved.fish.size() || saved.weed_count > saved.weed_heights.size()) {
        return ESP_ERR_INVALID_VERSION;
    }
    if (header.version >= 2 &&
        (header.clock_minutes >= 24 * 60 || header.utc_half_hours < -24 || header.utc_half_hours > 28)) {
        return ESP_ERR_INVALID_VERSION;
    }
    if constexpr (MinVersion >= 3) {
        if (saved.prism_weed_count > saved.prism_weed_heights.size()) {
            return ESP_ERR_INVALID_VERSION;
        }
    }
    if constexpr (MinVersion >= 4) {
        if (saved.has_weed_traits > 1) {
            return ESP_ERR_INVALID_VERSION;
        }
    }
    Settings restored = default_settings_for(profile);
    if constexpr (std::is_same_v<Data, CurrentSnapshot>) {
        if (data.brightness_level > kAutomaticBrightnessLevel ||
            data.prism_brightness_level >= std::size(kPrismBrightnessLevels) ||
            saved.has_round_weed_traits > 1) {
            return ESP_ERR_INVALID_VERSION;
        }
        restored.brightness_level = data.brightness_level;
        restored.prism_brightness_level = data.prism_brightness_level;
        ecosystem = saved;
    } else {
        ecosystem = migrate(saved);
    }
    restored.theme = header.theme;
    restored.prism_viewport_scale = header.prism_scale;
    restored.prism_enabled = (header.flags & enabled) != 0;
    restored.prism_mirror_h = (header.flags & horizontal) != 0;
    restored.prism_mirror_v = (header.flags & vertical) != 0;
    restored.sonar_visible = (header.flags & sonar_off) == 0;
    restored.smart_night = (header.flags & smart_night_off) == 0;
    if (header.version >= 2) {
        restored.clock_enabled = (header.flags & clock_on) != 0;
        restored.ntp_enabled = (header.flags & ntp_on) != 0;
        restored.utc_offset_minutes = header.utc_half_hours * 30;
        if (header.version >= 6 && (header.flags & extra_quarter_hour) && header.utc_half_hours < 28) {
            restored.utc_offset_minutes += 15;
        }
        restored.clock_minutes = header.clock_minutes;
    }
    settings = restored;
    return ESP_OK;
}

esp_err_t load_legacy_snapshot(nvs_handle_t handle, const BoardProfile& profile,
                               Settings& settings, EcosystemSave& ecosystem)
{
    size_t size = 0;
    const esp_err_t result = snapshot_size(handle, legacy_save_key, size);
    if (result != ESP_OK) {
        return result;
    }
    if (size == sizeof(CurrentSnapshot)) {
        return load_snapshot<CurrentSnapshot, previous_save_version>(handle, legacy_save_key, profile, settings, ecosystem);
    }
    if (size == sizeof(SnapshotV4)) {
        return load_snapshot<SnapshotV4, 4>(handle, legacy_save_key, profile, settings, ecosystem);
    }
    if (size == sizeof(SnapshotV3)) {
        return load_snapshot<SnapshotV3, 3>(handle, legacy_save_key, profile, settings, ecosystem);
    }
    if (size == sizeof(LegacySnapshot)) {
        return load_snapshot<LegacySnapshot, 1, 2>(handle, legacy_save_key, profile, settings, ecosystem);
    }
    return ESP_ERR_INVALID_VERSION;
}

}

esp_err_t Storage::init()
{
    const esp_err_t result = nvs_flash_init();
    return result == ESP_OK ? nvs_open("termtank", NVS_READWRITE, &handle_) : result;
}

esp_err_t Storage::load(const BoardProfile& profile, const Features& features, Settings& settings, EcosystemSave& ecosystem)
{
    writes_allowed_ = false;
    loaded_legacy_ = false;
    if (!handle_) {
        return ESP_ERR_INVALID_STATE;
    }
    size_t size = 0;
    esp_err_t result = snapshot_size(handle_, save_key, size);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        result = snapshot_size(handle_, previous_save_key, size);
        if (result == ESP_ERR_NVS_NOT_FOUND) {
            result = load_legacy_snapshot(handle_, profile, settings, ecosystem);
        } else if (result == ESP_OK) {
            result = size == sizeof(CurrentSnapshot)
                ? load_snapshot<CurrentSnapshot, previous_save_version>(handle_, previous_save_key, profile, settings, ecosystem)
                : ESP_ERR_INVALID_VERSION;
        }
        loaded_legacy_ = result == ESP_OK;
    } else if (result == ESP_OK) {
        result = size == sizeof(CurrentSnapshot)
            ? load_snapshot<CurrentSnapshot, save_version>(handle_, save_key, profile, settings, ecosystem)
            : ESP_ERR_INVALID_VERSION;
    }
    if (result == ESP_OK && !features.prism) {
        settings.prism_enabled = false;
    }
    uint8_t language{};
    size = sizeof(language);
    if (nvs_get_blob(handle_, language_key, &language, &size) == ESP_OK && size == sizeof(language) &&
        language == static_cast<uint8_t>(Language::English)) {
        settings.language = Language::English;
    }
    writes_allowed_ = result == ESP_OK || result == ESP_ERR_NVS_NOT_FOUND;
    return result;
}

bool Storage::needs_language_setup() const
{
    uint8_t done{};
    size_t size = sizeof(done);
    return !handle_ || nvs_get_blob(handle_, language_done_key, &done, &size) != ESP_OK ||
           size != sizeof(done) || done != 1;
}

esp_err_t Storage::save_language(Language language) const
{
    const auto value = static_cast<uint8_t>(language);
    uint8_t stored{};
    size_t size = sizeof(stored);
    if (nvs_get_blob(handle_, language_key, &stored, &size) == ESP_OK && size == sizeof(stored) && stored == value) {
        return ESP_OK;
    }
    const auto result = nvs_set_blob(handle_, language_key, &value, sizeof(value));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

esp_err_t Storage::complete_language_setup(Language language) const
{
    if (!handle_) {
        return ESP_ERR_INVALID_STATE;
    }
    // A power loss between commits must leave the language picker available on the next boot.
    if (const auto result = save_language(language); result != ESP_OK) {
        return result;
    }
    constexpr uint8_t done = 1;
    const auto result = nvs_set_blob(handle_, language_done_key, &done, sizeof(done));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

ConsoleTokens Storage::load_console_tokens() const
{
    ConsoleTokens tokens{};
    size_t size = sizeof(tokens);
    if (nvs_get_blob(handle_, console_tokens_key, &tokens, &size) != ESP_OK || size != sizeof(tokens)) {
        tokens = {};
    }
    return tokens;
}

esp_err_t Storage::save_console_tokens(const ConsoleTokens& tokens) const
{
    const auto result = nvs_set_blob(handle_, console_tokens_key, &tokens, sizeof(tokens));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

bool Storage::load_console_enabled() const
{
    uint8_t enabled = 1;
    size_t size = sizeof(enabled);
    return nvs_get_blob(handle_, console_enabled_key, &enabled, &size) != ESP_OK ||
           size != sizeof(enabled) || enabled != 0;
}

esp_err_t Storage::save_console_enabled(bool enabled) const
{
    const uint8_t value = enabled;
    const auto result = nvs_set_blob(handle_, console_enabled_key, &value, sizeof(value));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

uint8_t Storage::load_scene_mode() const
{
    uint8_t mode = 0;
    size_t size = sizeof(mode);
    return nvs_get_blob(handle_, scene_mode_key, &mode, &size) == ESP_OK && size == sizeof(mode) ? mode : 0;
}

esp_err_t Storage::save_scene_mode(uint8_t mode) const
{
    const auto result = nvs_set_blob(handle_, scene_mode_key, &mode, sizeof(mode));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

uint8_t Storage::load_music_volume() const
{
    uint8_t level = 0;
    size_t size = sizeof(level);
    if (nvs_get_blob(handle_, music_volume_key, &level, &size) != ESP_OK || size != sizeof(level) ||
        level < 1 || level > 5) {
        return 2;
    }
    return level;
}

esp_err_t Storage::save_music_volume(uint8_t level) const
{
    if (level < 1 || level > 5) {
        return ESP_ERR_INVALID_ARG;
    }
    const auto result = nvs_set_blob(handle_, music_volume_key, &level, sizeof(level));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

esp_err_t Storage::save(const Settings& settings, const EcosystemSave& ecosystem) const
{
    if (!writes_allowed_) {
        return ESP_ERR_INVALID_STATE;
    }
    CurrentSnapshot data{};
    auto& header = data.header;
    header.theme = settings.theme;
    header.prism_scale = settings.prism_viewport_scale;
    const auto minutes = settings.utc_offset_minutes;
    const bool quarter = minutes % 30 != 0;
    header.utc_half_hours = static_cast<int8_t>((minutes - (quarter ? 15 : 0)) / 30);
    header.clock_minutes = settings.clock_minutes;
    header.flags = (settings.prism_enabled ? enabled : 0) |
                   (settings.prism_mirror_h ? horizontal : 0) |
                   (settings.prism_mirror_v ? vertical : 0) |
                   (settings.sonar_visible ? 0 : sonar_off) |
                   (settings.clock_enabled ? clock_on : 0) |
                   (settings.ntp_enabled ? ntp_on : 0) |
                   (settings.smart_night ? 0 : smart_night_off) |
                   (quarter ? extra_quarter_hour : 0);
    data.brightness_level = settings.brightness_level;
    data.prism_brightness_level = settings.prism_brightness_level;
    data.ecosystem = ecosystem;
    if (const auto result = save_language(settings.language); result != ESP_OK) {
        return result;
    }
    const esp_err_t result = nvs_set_blob(handle_, save_key, &data, sizeof(data));
    return result == ESP_OK ? nvs_commit(handle_) : result;
}

}
