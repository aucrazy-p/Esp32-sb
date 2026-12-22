#pragma once

#include <optional>

#include "core/battery.h"
#include "core/features.h"
#include "network_editor.h"
#include "render/canvas_rgb565.h"
#include "sys/storage_nvs.h"

namespace tt {

class TouchMenu {
public:
    bool visible() const { return visible_; }
    uint32_t clock_edit_revision() const { return clock_edit_revision_; }
    void begin_language_setup();
    bool take_language_setup_completed()
    {
        const bool completed = language_setup_completed_;
        language_setup_completed_ = false;
        return completed;
    }
    void open();
    void open_clock();
    void set_features(Features features);
    void set_battery(std::optional<BatteryStatus> battery)
    {
        // Keep the tab hit areas fixed until the current touch ends.
        if (!pressed_pos_) {
            battery_ = battery;
        }
    }
    void update_network() { network_menu_.update(features_.keyboard); }
    void set_provisioning(Provisioning& provisioning) { network_menu_.set_provisioning(provisioning); }
    NetworkMenu::Page network_page() const { return network_menu_.page(); }
    void close();
    void set_console_status(bool enabled, unsigned paired) { network_menu_.set_console_status(enabled, paired); }
    std::optional<bool> take_console_enabled() { return network_menu_.take_console_enabled(); }
    bool take_clear_pairing() { return network_menu_.take_clear_pairing(); }
    void draw_pair_code(Canvas& canvas, const BoardProfile& board, int w, int h, const Settings& settings,
                        unsigned code) const;
    void press(Pixels position)
    {
        if (!pressed_pos_) {
            press_start_ = position;
        }
        pressed_pos_ = position;
    }
    void cancel_press()
    {
        pressed_pos_.reset();
        press_start_.reset();
    }
    // Returns whether the aquarium is visible behind the menu. Pair with draw() in the same frame.
    bool prepare_background(Canvas& canvas, const BoardProfile& board, int w, int h,
                            const Ecosystem& ecosystem, const Settings& settings,
                            std::optional<unsigned> local_minutes, const NetworkClock& network) const;
    void draw(Canvas& canvas, const BoardProfile& board, int w, int h,
              const Ecosystem& ecosystem, const Settings& settings,
              std::optional<unsigned> local_minutes, const NetworkClock& network) const;
    void release(Pixels start, Pixels end, const BoardProfile& board, int w, int h,
                 Ecosystem& ecosystem, Settings& settings, unsigned local_minutes,
                 NetworkClock& network);

private:
    enum class Tab : unsigned { Biology, Scape, System };
    enum class Page : unsigned {
        Root, Archive, Clock, Prism, Biology, Scape, System, Themes, Brightness, Hour, Minute, TimeZone, PrismViewport, LanguagePicker,
    };
    enum class Action : unsigned;
    struct Selection;
    struct View;
    struct ViewTarget {
        Canvas* canvas{};
        Canvas* occlusion{};
    };

    Selection view(ViewTarget target, const BoardProfile& board, int w, int h, const Ecosystem& ecosystem,
                   const Settings& settings, std::optional<unsigned> local_minutes,
                   const NetworkClock& network,
                   std::optional<Pixels> start = {}, std::optional<Pixels> end = {}) const;
    void activate(Selection selection, Ecosystem& ecosystem, Settings& settings,
                  unsigned local_minutes, NetworkClock& network, bool compact_square);

    bool visible_{};
    bool language_setup_{};
    bool language_setup_completed_{};
    Page language_return_ = Page::Root;
    Tab tab_ = Tab::Biology;
    Page page_ = Page::Root;
    unsigned species_{};
    unsigned archive_index_{};
    uint32_t clock_edit_revision_{};
    std::optional<int16_t> pending_offset_;
    Features features_{};
    std::optional<BatteryStatus> battery_;
    NetworkMenu network_menu_;
    std::optional<Pixels> pressed_pos_{};
    std::optional<Pixels> press_start_{};
    std::optional<SpeciesId> release_pending_{};
    double release_until_{};
    char notice_buffer_[48]{};
    const char* notice_{};
    double notice_until_{};
};

}
