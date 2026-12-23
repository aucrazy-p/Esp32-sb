#pragma once

#include <cstdint>
#include <optional>

#include "esp_err.h"
#include "nvs.h"

#include "core/ecosystem.h"
#include "core/features.h"
#include "core/settings.h"
#include "sys/console_tokens.h"

namespace tt {

class Storage {
public:
    esp_err_t init();
    esp_err_t load(const BoardProfile& profile, const Features& features, Settings& settings, EcosystemSave& ecosystem);
    esp_err_t save(const Settings& settings, const EcosystemSave& ecosystem) const;
    ConsoleTokens load_console_tokens() const;
    esp_err_t save_console_tokens(const ConsoleTokens& tokens) const;
    bool load_console_enabled() const;
    esp_err_t save_console_enabled(bool enabled) const;
    uint8_t load_scene_mode() const;
    esp_err_t save_scene_mode(uint8_t mode) const;
    uint8_t load_music_volume() const;
    esp_err_t save_music_volume(uint8_t level) const;
    bool needs_language_setup() const;
    esp_err_t complete_language_setup(Language language) const;
    bool loaded_legacy() const { return loaded_legacy_; }

private:
    esp_err_t save_language(Language language) const;

    nvs_handle_t handle_{};
    bool writes_allowed_{};
    bool loaded_legacy_{};
};

}
