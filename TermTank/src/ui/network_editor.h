#pragma once

#include <array>
#include <optional>

#include "board_description.h"
#include "core/features.h"
#include "core/language.h"
#include "phone_provisioning.h"
#include "render/canvas_rgb565.h"
#include "theme_palettes.h"
#include "sys/net_ntp.h"

namespace tt {

namespace layout { struct NetworkLayout; }
struct ControlPainter;

const char* network_label(NetworkClockStatus status, Translation tr);

class NetworkEditor {
public:
    enum class Action { None, Back, Connect };

    void open(const NetworkAccessPoint* ap);
    void set_error(NetworkClockStatus status) { error_ = status; }
    bool has_connection_error() const { return error_ != NetworkClockStatus::Off && error_ != NetworkClockStatus::SaveFailed; }
    const char* ssid() const { return ssid_.data(); }
    const char* password() const { return password_.data(); }

    void draw(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
              std::optional<Pixels> pressed, Translation tr) const;
    Action tap(Pixels start, Pixels end, const BoardProfile& board, int w, int h);

private:
    bool valid() const;
    void type(char character);

    std::array<char, 33> ssid_{};
    std::array<char, 65> password_{};
    NetworkClockStatus error_ = NetworkClockStatus::Off;
    unsigned page_{};
    unsigned signal_{};
    bool locked_{};
    bool uppercase_{};
    bool editing_password_{};
    bool show_password_{};
};

class NetworkMenu {
public:
    enum class Page { Closed, List, Keyboard, Forget, Welcome, Console, ClearPairing, Phone };
    enum class Navigation { Stay, CloseMenu };

    Page page() const { return page_; }
    bool active() const { return page_ != Page::Closed; }
    void set_provisioning(Provisioning& provisioning) { provisioning_ = &provisioning; }
    void open(NetworkClock& network, bool compact_square);
    void close();
    void update(bool keyboard_available);
    void draw(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
              std::optional<Pixels> press_start, std::optional<Pixels> pressed, const Features& features, Translation tr) const;
    void set_console_status(bool enabled, unsigned paired);
    std::optional<bool> take_console_enabled();
    bool take_clear_pairing();
    Navigation release(Pixels start, Pixels end, const BoardProfile& board, int w, int h, const Features& features);

private:
#ifndef ESP_PLATFORM
    void describe_controls(const layout::NetworkLayout& box, std::optional<Pixels> press_start,
                           std::optional<Pixels> pressed, bool keyboard_available, Translation tr) const;
#endif

    void draw_compact(Canvas& canvas, const layout::NetworkLayout& box, const ThemePalette& theme,
                      std::optional<Pixels> press_start, std::optional<Pixels> pressed, Translation tr) const;
    void draw_console_status(const layout::NetworkLayout& box, const ControlPainter& paint,
                             const ControlPainter& small, Translation tr) const;
    enum class ConnectionCard { PhoneFailed, Joining, Unsaved, Saved, Failed };
    ConnectionCard connection_card() const;
    Navigation handle_phone_action(ProvisionNavigation action);
    void return_from_phone();
    bool compact_failure() const;
    bool open_phone();
    void open_credentials(const NetworkAccessPoint* ap, bool keyboard_available);
    void join(std::string_view ssid, std::string_view password, bool from_editor);
    void cancel_join();

    NetworkClock* network_{};
    Provisioning* provisioning_{};
    NetworkEditor editor_;
    ProvisionPage phone_page_ = ProvisionPage::Code;
    std::array<char, 33> last_open_ssid_{};
    Page page_ = Page::Closed;
    NetworkClockStatus error_ = NetworkClockStatus::Off;
    int scroll_{};
    bool compact_square_{};
    bool open_networks_{};
    bool joining_{};
    bool phone_start_failed_{};
    bool from_editor_{};
    bool first_connection_{};
    bool console_supported_{};
    bool console_enabled_{};
    bool clear_pairing_{};
    unsigned paired_{};
    std::optional<bool> console_request_;
};

}
