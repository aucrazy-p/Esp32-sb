#include "network_editor.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "layout/network_layout.h"

namespace tt {
namespace {

constexpr std::array<std::string_view, 5> character_pages = {
    "abcdefghijklmn", "opqrstuvwxyz", "1234567890-_.@", "!#$%&*()+={}?^", "[]\\|:;\"',/<>~" "\x60"
};

using enum layout::ToolKey;
using layout::keyboard;
using layout::network_layout;

char letter_on_page(unsigned page, unsigned index, bool uppercase)
{
    const char letter = character_pages[page][index];
    return uppercase && letter >= 'a' && letter <= 'z' ? letter - 'a' + 'A' : letter;
}

std::string_view password_tail(std::string_view value, int width, FontFace font)
{
    while (!value.empty() && Canvas::measure(value, font).x > width) {
        value.remove_prefix(1);
    }
    return value;
}

constexpr int kListDragDistance = 12;

std::optional<int> list_drag(PixelRect list, std::optional<Pixels> start, std::optional<Pixels> current)
{
    if (!start || !current || !list.contains(start->x, start->y)) {
        return std::nullopt;
    }
    const int dx = current->x - start->x;
    const int dy = current->y - start->y;
    if (std::abs(dy) < kListDragDistance || std::abs(dy) <= std::abs(dx)) {
        return std::nullopt;
    }
    return dy;
}

void menu_background(Canvas& canvas, int w, int h, const ThemePalette& theme, bool round)
{
    canvas.full_view();
    canvas.rect({0, 0, w, h}, theme.menu_bg);
    if (round) {
        const int radius = std::min(w, h) / 2 - 2;
        canvas.round_outline({w / 2 - radius, h / 2 - radius, radius * 2, radius * 2}, radius,
                             mix565(theme.menu_bg, theme.hud_muted, 145));
    } else {
        canvas.round_outline({0, 0, w, h}, 8, mix565(theme.menu_bg, theme.hud_muted, 145));
    }
}

bool failed_connection(NetworkClockStatus status)
{
    return status == NetworkClockStatus::AuthenticationFailed || status == NetworkClockStatus::NetworkNotFound ||
           status == NetworkClockStatus::SaveFailed || status == NetworkClockStatus::Error;
}


}

const char* network_label(NetworkClockStatus status, Translation tr)
{
    switch (status) {
    case NetworkClockStatus::Off: return tr("已关闭", "Off");
    case NetworkClockStatus::NoSavedNetwork: return tr("未配置", "Not set up");
    case NetworkClockStatus::Connecting: return tr("连接中", "Joining");
    case NetworkClockStatus::Connected: return tr("已连接", "Online");
    case NetworkClockStatus::Syncing: return tr("校时中", "Syncing");
    case NetworkClockStatus::Synchronized: return tr("已校时", "Synced");
    case NetworkClockStatus::AuthenticationFailed: return tr("请确认密码", "Check password");
    case NetworkClockStatus::NetworkNotFound: return tr("找不到网络", "Not found");
    case NetworkClockStatus::SaveFailed: return tr("保存失败", "Save failed");
    case NetworkClockStatus::SyncFailed: return tr("校时失败", "Sync failed");
    case NetworkClockStatus::Error: return tr("连接失败", "Failed");
    }
    return tr("连接失败", "Failed");
}

void NetworkEditor::open(const NetworkAccessPoint* ap)
{
    *this = {};
    if (ap) {
        ssid_ = ap->ssid;
        locked_ = editing_password_ = true;
        signal_ = signal_bars(ap->rssi);
    }
}

bool NetworkEditor::valid() const
{
    return (!locked_ || password_[0]) && NetworkClock::valid_credentials(ssid(), password());
}

void NetworkEditor::type(char character)
{
    char* text = editing_password_ ? password_.data() : ssid_.data();
    const size_t capacity = editing_password_ ? password_.size() : ssid_.size();
    const size_t size = std::strlen(text);
    if (character == '\b') {
        if (size != 0) {
            text[size - 1] = 0;
        }
    } else if (size < capacity - 1) {
        text[size] = character;
        text[size + 1] = 0;
    }
    error_ = NetworkClockStatus::Off;
}

void NetworkEditor::draw(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
                         std::optional<Pixels> pressed, Translation tr) const
{
    const auto box = keyboard(board, w, h);
    const auto font = board.ui.compact ? FontFace::UiSmall : FontFace::UiLarge;
    const ControlPainter paint{&canvas, theme, font, pressed};
    const ControlPainter small{&canvas, theme, FontFace::UiCompact, pressed};
    const auto muted = mix565(theme.hud_muted, theme.hud_text, 155);
    const auto danger = theme.slots[COLOR_SLOT_CORAL];
    const auto accent = theme.menu_card_active;
    const int radius = box.positions.radius;
    menu_background(canvas, w, h, theme, box.round);
#ifndef ESP_PLATFORM
    const bool inspect = control_inspection_active();
    if (inspect) {
        const auto report = [&](std::string_view id, std::string_view label, PixelRect area, bool enabled = true) {
            describe_control({id, label, box.control(area), true, enabled});
        };
        report("keyboard.ssid", tr("网络名", "SSID"), box.name(), !locked_);
        report("keyboard.password", tr("密码", "Password"), box.password());
        report("keyboard.toggle_password", show_password_ ? tr("隐藏", "Hide") : tr("显示", "Show"), box.show());
        for (unsigned i = 0; i < character_pages[page_].size(); ++i) {
            const char symbol = letter_on_page(page_, i, uppercase_);
            char id[24];
            std::snprintf(id, sizeof(id), "keyboard.key.%u", static_cast<unsigned char>(symbol));
            report(id, std::string_view(&symbol, 1), box.letter(i));
        }
        report("keyboard.previous", "‹", box.tool(Previous));
        report("keyboard.next", "›", box.tool(Next));
        report("keyboard.case", uppercase_ ? tr("小写", "abc") : tr("大写", "ABC"), box.tool(Case));
        report("keyboard.space", tr("空格", "Space"), box.tool(Space));
        report("keyboard.delete", tr("删除", "Del"), box.tool(Delete));
        report("keyboard.back", tr("返回", "Back"), box.form(false));
        report("keyboard.connect", tr("连接", "Join"), box.form(true), valid());
    }
#endif

    auto name = box.name();
    paint.box(name, !editing_password_ && !locked_, false, radius);
    name = inset(name, 12, 2);
    if (locked_) {
        paint.signal({name.x, center_y(name) - 9, 24, 18}, signal_);
        name.x += 33;
        name.w -= 66;
        small.label_right(box.name(), tr("加密  ", "Lock  "), muted);
    } else {
        small.label_left(name, tr("网络名", "SSID"), muted);
        const int pad = Canvas::measure(tr("网络名", "SSID"), small.font).x + 12;
        name.x += pad;
        name.w -= pad;
    }
    paint.label_left(name, fitting_prefix(ssid(), name.w, font), theme.hud_text);

    auto password_box = box.password();
    paint.box(password_box, editing_password_, false, radius);
    if (error_ == NetworkClockStatus::AuthenticationFailed) {
        canvas.round_outline(password_box, radius, danger);
    }
    password_box = inset(password_box, 12, 2);
#ifndef ESP_PLATFORM
    if (inspect) {
        describe_control({"keyboard.name_text", "", {{name, 0}, {name, 0}, {}}, true, false, true});
        describe_control({"keyboard.password_text", "", {{password_box, 0}, {password_box, 0}, {}},
                          true, false, true});
    }
#endif
    char masked[65]{};
    std::fill_n(masked, std::strlen(password()), '*');
    if (password_[0]) {
        paint.label_left(password_box, password_tail(show_password_ ? password() : masked, password_box.w, font), theme.hud_text);
    } else {
        small.label_left(password_box, tr("密码  点此输入", "Enter password"), muted);
    }
    paint.button(box.show(), show_password_ ? tr("隐藏", "Hide") : tr("显示", "Show"), show_password_, false, radius);

    for (unsigned i = 0; i < character_pages[page_].size(); ++i) {
        const char symbol = letter_on_page(page_, i, uppercase_);
        paint.button(box.letter(i), std::string_view(&symbol, 1), false, false, radius);
    }
    paint.button(box.tool(Previous), "‹", false, false, radius);
    paint.button(box.tool(Next), "›", false, false, radius);
    paint.button(box.tool(Case), uppercase_ ? tr("小写", "abc") : tr("大写", "ABC"), false, false, radius);
    (box.round && tr.language == Language::English ? small : paint).button(box.tool(Space), tr("空格", "Space"), false, false, radius);
    paint.button(box.tool(Delete), tr("删除", "Del"), false, false, radius);

    paint.button(box.form(false), tr("返回", "Back"), false, false, radius);
    auto connect = paint;
    if (!valid()) {
        connect.pressed.reset();
    }
    connect.button(box.form(true), tr("连接", "Join"), valid(), !valid(), radius);
    const auto status = box.status();
    if (error_ == NetworkClockStatus::NetworkNotFound) {
        small.label({status.x, status.y, status.w, status.h / 2}, tr("设备只支持 2.4 GHz", "2.4 GHz only"), danger);
        small.label({status.x, center_y(status), status.w, status.h / 2},
                    box.wide ? tr("开启路由器 2.4 GHz", "Enable 2.4 GHz") : tr("请确认路由器开了 2.4 GHz", "Enable 2.4 GHz on your router"), danger);
    } else if (error_ != NetworkClockStatus::Off) {
        small.label(status, error_ == NetworkClockStatus::AuthenticationFailed && !box.wide ?
                    tr("连接失败，请确认密码", "Check your password") : network_label(error_, tr), danger);
    } else {
        char text[56];
        const char* letter_case = uppercase_ ? tr("大写", "ABC") : tr("小写", "abc");
        if (box.wide) {
            std::snprintf(text, sizeof(text), "%u/5 · %s", page_ + 1, letter_case);
        } else if (editing_password_) {
            std::snprintf(text, sizeof(text), tr("%u/5 · %s · %u 位", "%u/5 · %s · %u"), page_ + 1, letter_case,
                          static_cast<unsigned>(std::strlen(password())));
        } else {
            std::snprintf(text, sizeof(text), tr("%u/5 · %s · 正在输入网络名", "%u/5 · %s · SSID"), page_ + 1, letter_case);
        }
        small.label(status, text, editing_password_ ? accent : muted);
    }
}

NetworkEditor::Action NetworkEditor::tap(Pixels start, Pixels end, const BoardProfile& board, int w, int h)
{
    const auto box = keyboard(board, w, h);
    const auto hit = [&](PixelRect key) {
        const auto geometry = box.control(key);
        return geometry.contains(start) && geometry.contains(end);
    };
    if (hit(box.form(false))) {
        return Action::Back;
    }
    if (hit(box.form(true))) {
        return valid() ? Action::Connect : Action::None;
    }
    if (hit(box.password())) {
        editing_password_ = true;
    } else if (!locked_ && hit(box.name())) {
        editing_password_ = false;
    } else if (hit(box.show())) {
        show_password_ = !show_password_;
    } else if (hit(box.tool(Previous))) {
        page_ = (page_ + character_pages.size() - 1) % character_pages.size();
    } else if (hit(box.tool(Next))) {
        page_ = (page_ + 1) % character_pages.size();
    } else if (hit(box.tool(Case))) {
        uppercase_ = !uppercase_;
    } else if (hit(box.tool(Space))) {
        type(' ');
    } else if (hit(box.tool(Delete))) {
        type('\b');
    } else {
        for (unsigned i = 0; i < character_pages[page_].size(); ++i) {
            if (hit(box.letter(i))) {
                type(letter_on_page(page_, i, uppercase_));
                break;
            }
        }
    }
    return Action::None;
}


void NetworkMenu::open(NetworkClock& network, bool compact_square)
{
    compact_square_ = compact_square;
    open_networks_ = false;
    network_ = &network;
    page_ = Page::List;
    last_open_ssid_.fill(0);
    scroll_ = 0;
    error_ = NetworkClockStatus::Off;
    if (!compact_square_) {
        network.scan();
    }
}

void NetworkMenu::close()
{
    if (page_ == Page::Phone) {
        provisioning_->close();
    }
    phone_start_failed_ = false;
    if (joining_) {
        cancel_join();
    }
    if (network_ && !network_->has_saved_network()) {
        network_->stop();
    }
    page_ = Page::Closed;
    editor_ = {};
    network_ = nullptr;
}

void NetworkMenu::set_console_status(bool enabled, unsigned paired)
{
    console_supported_ = true;
    console_enabled_ = enabled;
    paired_ = paired;
}

std::optional<bool> NetworkMenu::take_console_enabled()
{
    const auto request = console_request_;
    console_request_.reset();
    return request;
}

bool NetworkMenu::take_clear_pairing()
{
    const bool requested = clear_pairing_;
    clear_pairing_ = false;
    return requested;
}

void NetworkMenu::return_from_phone()
{
    page_ = Page::List;
    if (!compact_square_) {
        network_->scan();
    }
}

bool NetworkMenu::open_phone()
{
    if (!provisioning_) {
        return false;
    }
    open_networks_ = false;
    last_open_ssid_.fill(0);
    phone_start_failed_ = !provisioning_->start(*network_);
    if (!phone_start_failed_) {
        phone_page_ = ProvisionPage::Code;
        page_ = Page::Phone;
    }
    return !phone_start_failed_;
}

void NetworkMenu::open_credentials(const NetworkAccessPoint* ap, bool keyboard_available)
{
    if (!keyboard_available) {
        open_phone();
        return;
    }
    if (!ap) {
        phone_start_failed_ = false;
    }
    editor_.open(ap);
    page_ = Page::Keyboard;
}

void NetworkMenu::join(std::string_view ssid, std::string_view password, bool from_editor)
{
    phone_start_failed_ = false;
    first_connection_ = !network_->has_saved_network();
    from_editor_ = from_editor;
    if (network_->connect(ssid, password, true) == ESP_OK) {
        joining_ = true;
        page_ = Page::List;
        error_ = NetworkClockStatus::Off;
    } else if (from_editor_) {
        editor_.set_error(network_->status());
    } else {
        error_ = network_->status();
    }
}

void NetworkMenu::cancel_join()
{
    joining_ = false;
    editor_ = {};
    network_->connect_saved();
    page_ = Page::List;
}

void NetworkMenu::update(bool keyboard_available)
{
    if (page_ == Page::Keyboard && !keyboard_available) {
        editor_ = {};
        page_ = Page::List;
        open_phone();
        return;
    }
    if (page_ == Page::Phone) {
        const auto phone = provisioning_->view(false);
        if (phone.state == ProvisionState::Connecting) {
            phone_page_ = ProvisionPage::Code;
        }
        if (phone.state == ProvisionState::Idle && phone.reason == ProvisionExit::StartFailed) {
            phone_start_failed_ = true;
            return_from_phone();
        }
        return;
    }
    if (!joining_) {
        if (page_ == Page::Keyboard && editor_.has_connection_error() && network_->online() &&
            network_->configuration_accepted() && std::string_view(editor_.ssid()) == network_->ssid()) {
            editor_ = {};
            page_ = Page::List;
            scroll_ = 0;
        }
        if ((page_ == Page::Console || page_ == Page::ClearPairing) && !network_->has_saved_network()) {
            page_ = Page::List;
        }
        return;
    }
    if (network_->online() && network_->configuration_accepted()) {
        joining_ = false;
        editor_ = {};
        page_ = first_connection_ ? Page::Welcome : Page::List;
        scroll_ = 0;
        return;
    }
    const auto status = network_->status();
    if (status == NetworkClockStatus::NoSavedNetwork || status == NetworkClockStatus::Off) {
        joining_ = false;
        editor_ = {};
        page_ = Page::List;
    } else if (failed_connection(status)) {
        joining_ = false;
        if (from_editor_ && keyboard_available) {
            editor_.set_error(status);
            page_ = Page::Keyboard;
        } else {
            error_ = status;
        }
        if (network_->has_saved_network()) {
            network_->connect_saved();
        }
        if (from_editor_ && !keyboard_available) {
            editor_ = {};
            open_phone();
        }
    }
}

#ifndef ESP_PLATFORM
void NetworkMenu::describe_controls(const layout::NetworkLayout& box, std::optional<Pixels> press_start,
                                    std::optional<Pixels> pressed, bool keyboard_available, Translation tr) const
{
    const auto report = [&](std::string_view id, std::string_view label, PixelRect area, bool enabled = true) {
        describe_control({id, label, box.button(area), true, enabled});
    };
    switch (page_) {
    case Page::ClearPairing:
    case Page::Forget:
        report("network.cancel", tr("取消", "Cancel"), box.modal_button(0));
        report("network.confirm", page_ == Page::Forget ? tr("忘记", "Forget") : tr("清除", "Clear"), box.modal_button(1));
        return;
    case Page::Welcome:
        report("network.confirm", tr("知道了", "OK"), box.modal_button(0, true));
        return;
    case Page::Console:
        report("network.back", box.round ? tr("‹ 控制台", "‹ Console") : tr("‹ 返回", "‹ Back"), box.back());
        if (!box.round && !box.wide) {
            report("network.close", "×", box.close());
        }
        describe_control({"network.console_toggle", console_enabled_ ? "ON" : "OFF",
                          box.panel_control(box.console_toggle())});
        report("network.console_clear", tr("清除已配对设备", "Unpair all"), box.console_clear());
        return;
    case Page::List:
        break;
    default:
        return;
    }

    const auto list = box.list();
    describe_control({"network.list", "", {{list, 0}, {list, 0}, {}}, true, false, true});
    const auto card = connection_card();
    const bool failed = card == ConnectionCard::Failed;
    const bool scanning = network_->scan_status() == NetworkScanStatus::Scanning;
    const auto results = network_->access_points();
    const bool empty = !scanning && results.empty();

    report("network.back", box.round ? tr("‹ 网络", "‹ Wi-Fi") : tr("‹ 返回", "‹ Back"), box.back(), !joining_);
    if (!box.round && !box.wide) {
        report("network.close", "×", box.close(), !joining_);
    }
    if (card == ConnectionCard::Joining) {
        report("network.cancel_join", tr("取消", "Cancel"), box.cancel());
    } else if (card == ConnectionCard::Saved || failed) {
        report("network.forget", tr("忘记", "Forget"), box.forget(failed), !joining_);
        if (failed) {
            report("network.retry", tr("重试", "Retry"), box.retry(), !joining_);
        }
    }
    if (box.console_entry && !joining_) {
        describe_control({"network.console", tr("网页控制台", "Web console"), box.panel_control(box.console_link())});
    }
    if (!box.round || !empty) {
        report("network.refresh", tr("刷新", "Scan"), box.refresh(false), !joining_ && !scanning);
    }
    if (empty) {
        report("network.rescan", tr("再扫一次", "Rescan"), box.refresh(true), !joining_);
    } else if (!scanning) {
        const auto drag = joining_ ? std::nullopt : list_drag(list, press_start, pressed);
        const int scroll = std::clamp(scroll_ - drag.value_or(0), 0, box.max_scroll(results.size()));
        for (size_t i = 0; i < results.size(); ++i) {
            const auto row = box.row(static_cast<int>(i), scroll);
            if (row.y + row.h <= list.y || row.y >= list.y + list.h) {
                continue;
            }
            char id[24];
            std::snprintf(id, sizeof(id), "network.row.%u", static_cast<unsigned>(i));
            describe_control({id, results[i].name(), box.list_control(row), true, !joining_ && !drag});
        }
    }
    if (keyboard_available) {
        report("network.manual", box.round ? tr("手动", "Type") : tr("手动输入", "Manual"), box.manual(), !joining_);
    }
    report("network.phone_setup", tr("手机配网 ›", "Phone ›"), box.phone(keyboard_available), provisioning_ && !joining_);
}
#endif

static bool is_open_network(const NetworkAccessPoint& ap)
{
    return ap.security == NetworkSecurity::Open;
}

NetworkMenu::ConnectionCard NetworkMenu::connection_card() const
{
    if (joining_) {
        return ConnectionCard::Joining;
    }
    if (phone_start_failed_) {
        return ConnectionCard::PhoneFailed;
    }
    if (!network_->has_saved_network()) {
        return ConnectionCard::Unsaved;
    }
    return !network_->online() && failed_connection(network_->status()) ? ConnectionCard::Failed : ConnectionCard::Saved;
}

bool NetworkMenu::compact_failure() const
{
    return !phone_start_failed_ &&
        ((last_open_ssid_[0] && failed_connection(error_)) ||
         (network_->has_saved_network() && !network_->online() && failed_connection(network_->status())));
}

void NetworkMenu::draw_compact(Canvas& canvas, const layout::NetworkLayout& box, const ThemePalette& theme,
                               std::optional<Pixels> press_start, std::optional<Pixels> pressed, Translation tr) const
{
    const ControlPainter paint{&canvas, theme, FontFace::UiSmall, pressed};
    const auto muted = mix565(theme.hud_muted, theme.hud_text, 155);
    const auto accent = theme.menu_card_active;
    const auto danger = theme.slots[COLOR_SLOT_CORAL];
    const int radius = box.panel_radius();
    const auto button = [&](std::string_view id, const char* label, PixelRect area,
                            bool active = false, bool enabled = true) {
#ifdef ESP_PLATFORM
        static_cast<void>(id);
#else
        describe_control({id, label, box.button(area), true, enabled});
#endif
        auto painter = paint;
        if (!enabled) {
            painter.pressed.reset();
        }
        painter.button(area, fitting_prefix(label, area.w - 8, paint.font), active, !enabled, radius);
    };
    const auto compact_text = [&](PixelRect area, std::string_view name, uint16_t color) {
        if (Canvas::measure(name, paint.font).x <= area.w) {
            paint.label(area, name, color);
            return;
        }
        const auto head = fitting_prefix(name, area.w / 2, paint.font);
        auto tail = name.substr(head.size());
        const int available = area.w - Canvas::measure(head, paint.font).x - Canvas::measure("…", paint.font).x;
        while (!tail.empty() && Canvas::measure(tail, paint.font).x > available) {
            Canvas::next_codepoint(tail);
        }
        char text[40];
        std::snprintf(text, sizeof(text), "%.*s…%.*s", static_cast<int>(head.size()), head.data(),
                      static_cast<int>(tail.size()), tail.data());
        paint.label(area, text, color);
    };
    const auto two_lines = [&](PixelRect area, std::string_view first, std::string_view second, uint16_t color) {
        area.h /= 2;
        paint.label(area, fitting_prefix(first, area.w, paint.font), color);
        area.y += area.h;
        compact_text(area, second, muted);
    };

    menu_background(canvas, box.scale.w, box.scale.h, theme, false);
    const auto& network = *network_;
    const bool saved = network.has_saved_network();
    const bool scanning = network.scan_status() == NetworkScanStatus::Scanning;
    const auto results = network.access_points();
    const bool empty = std::none_of(results.begin(), results.end(), is_open_network);
    const bool failed = compact_failure();
    const char* title = tr("网络", "Wi-Fi");
    switch (page_) {
    case Page::Welcome: title = tr("连接成功", "Connected"); break;
    case Page::Forget: title = tr("忘记网络", "Forget"); break;
    case Page::Console: title = tr("控制台", "Console"); break;
    case Page::ClearPairing: title = tr("清除配对", "Unpair"); break;
    default:
        title = joining_ ? tr("连接网络", "Joining") : open_networks_ ? tr("免密网络", "No password") :
                failed ? tr("连接失败", "Failed") : saved ? tr("当前网络", "Wi-Fi") : tr("网络", "Wi-Fi");
        break;
    }
    button("network.back", tr("‹ 返回", "‹ Back"), box.back(), false, !joining_);
    button("network.close", "×", box.close(), false, !joining_);
    paint.label(box.title(false), title, accent);

    switch (page_) {
    case Page::Forget: {
        auto name = box.modal();
        name.h /= 3;
        const std::string_view ssid = network.saved_ssid();
        const auto first = fitting_prefix(ssid, name.w, paint.font);
        paint.label(name, first, theme.hud_text);
        name.y += name.h;
        paint.label(name, ssid.substr(first.size()), theme.hud_text);
        name.y += name.h;
        paint.label(name, tr("断开控制台，需重新配网", "You'll need to reconnect."), muted);
        button("network.cancel", tr("取消", "Cancel"), box.modal_button(0), true);
        button("network.confirm", tr("忘记网络", "Forget"), box.modal_button(1));
        return;
    }
    case Page::ClearPairing: {
        char prompt[48];
        std::snprintf(prompt, sizeof(prompt), tr("清除 %u 台设备的配对？", "Unpair all (%u)?"), paired_);
        two_lines(box.modal(), prompt, tr("下次访问需重新配对", "Pair again next time."), theme.hud_text);
        button("network.cancel", tr("取消", "Cancel"), box.modal_button(0), true);
        button("network.confirm", tr("清除", "Clear"), box.modal_button(1));
        return;
    }
    case Page::Welcome:
        two_lines(box.modal(), network.saved_ssid(), console_enabled_ ? "termtank.local/console/" : network.ip_address(),
                  theme.hud_text);
        button("network.confirm", tr("知道了", "OK"), box.modal_button(0, true), true);
        return;
    case Page::Console: {
        const bool online = console_enabled_ && network.online();
        two_lines(box.console_address(), online ? tr("同一网络 · termtank.local", "Open termtank.local") :
                  console_enabled_ ? tr("未联网", "Offline") : tr("控制台已关闭", "Console off"), online ? network.ip_address() : "",
                  online ? accent : muted);
        button("network.console_toggle", console_enabled_ ? tr("关闭控制台", "Turn off console") : tr("开启控制台", "Turn on console"), box.console_toggle(), true);
        char clear[48];
        std::snprintf(clear, sizeof(clear), tr("清除配对 · %u 台", "Unpair all (%u)"), paired_);
        button("network.console_clear", clear, box.console_clear());
        return;
    }
    default:
        break;
    }

    if (joining_) {
        two_lines(box.modal(), network.ssid(), tr("正在连接，请稍候…", "Connecting..."), accent);
        button("network.cancel_join", tr("取消连接", "Cancel"), box.cancel());
        return;
    }

    if (!open_networks_) {
        if (failed) {
            const bool direct = last_open_ssid_[0] && failed_connection(error_);
            auto status = box.current();
            status.w = box.retry().x - status.x - 4;
            two_lines(status, network_label(direct ? error_ : network.status(), tr),
                      direct ? last_open_ssid_.data() : network.saved_ssid(), danger);
            button("network.retry", tr("重试", "Retry"), box.retry());
        } else if (saved) {
            two_lines(box.current(), phone_start_failed_ ? tr("配网开启失败", "Setup failed") :
                      network.online() ? tr("已连接", "Online") : network_label(network.status(), tr), network.saved_ssid(),
                      phone_start_failed_ ? danger : accent);
        } else {
            paint.label(box.current(), phone_start_failed_ ? tr("手机配网开启失败", "Setup failed") : tr("连接 2.4 GHz Wi-Fi", "Join a 2.4 GHz network"),
                        phone_start_failed_ ? danger : muted);
        }
        button("network.phone_setup", tr("手机配网", "Set up by phone"), box.compact_setup(saved), true, provisioning_ != nullptr);
        button("network.open", tr("免密连接", "Join without a password"), box.open_networks(saved));
        if (saved) {
            button("network.forget", tr("忘记网络", "Forget"), box.forget(failed));
            button("network.console", tr("控制台", "Console"), box.console_link(), false, box.console_entry);
        }
        return;
    }

    const auto list = box.list();
#ifndef ESP_PLATFORM
    describe_control({"network.list", "", {{list, 0}, {list, 0}, {}}, true, false, true});
#endif
    if (scanning) {
        two_lines(list, tr("正在搜索附近网络…", "Scanning..."), tr("请稍候", "Please wait"), theme.hud_text);
    } else if (empty) {
        two_lines(list, tr("未找到免密网络", "No networks found"), tr("可用手机配网", "Try using your phone"), muted);
    } else {
        const auto drag = list_drag(list, press_start, pressed);
        const int max_scroll = box.max_scroll(std::count_if(results.begin(), results.end(), is_open_network));
        const int scroll = std::clamp(scroll_ - drag.value_or(0), 0, max_scroll);
        canvas.viewport(list);
        int visible_index = 0;
        for (size_t index = 0; index < results.size(); ++index) {
            if (!is_open_network(results[index])) {
                continue;
            }
            const auto row = box.row(visible_index++, scroll);
            if (row.y + row.h <= list.y || row.y >= list.y + list.h) {
                continue;
            }
            const auto& ap = results[index];
            const auto geometry = box.list_control(row);
            const bool down = !drag && pressed && geometry.contains(*pressed);
#ifndef ESP_PLATFORM
            if (control_inspection_active()) {
                char id[24];
                std::snprintf(id, sizeof(id), "network.row.%u", static_cast<unsigned>(index));
                describe_control({id, ap.name(), geometry, true, !drag});
            }
#endif
            paint.box(row, down, down, radius);
            const auto box_text = inset(row, 10, 0);
            compact_text(box_text, ap.name(), down ? theme.menu_bg : theme.hud_text);
        }
        canvas.full_view();
        if (max_scroll) {
            const int height = std::max(10, list.h * list.h / (list.h + max_scroll));
            canvas.round_rect({list.x + list.w - 3, list.y + (list.h - height) * scroll / max_scroll, 3, height},
                              1, muted);
        }
    }

    button(empty ? "network.rescan" : "network.refresh", tr("重新扫描", "Rescan"), box.refresh(empty), false, !scanning);
    button("network.phone_setup", tr("手机配网", "Set up by phone"), box.phone(false), true, provisioning_ != nullptr);
}

void NetworkMenu::draw_console_status(const layout::NetworkLayout& box, const ControlPainter& paint,
                                      const ControlPainter& small, Translation tr) const
{
    const auto& network = *network_;
    const auto& theme = paint.theme;
    const auto accent = theme.menu_card_active;
    const auto muted = mix565(theme.hud_muted, theme.hud_text, 155);
    const int radius = box.panel_radius();
    const auto toggle = box.console_toggle();
    const auto label = box.console_label();
    paint.box(label, false, false, radius);
    paint.led_button(toggle, console_enabled_ ? "ON" : "OFF", console_enabled_, radius, true);
    paint.label_left({label.x + 12, label.y + 4, label.w - 24, label.h / 2}, tr("网页控制台", "Web console"), theme.hud_text);
    small.label_left({label.x + 12, center_y(label), label.w - 24, label.h / 2 - 2},
                     box.wide ? tr("浏览器管理鱼缸", "Tank controls") : tr("用手机或电脑浏览器管理鱼缸", "Manage your tank online"), muted);

    const auto address = box.console_address();
    paint.box(address, false, false, radius);
    const int line = Canvas::line_height(small.font);
    const int left = address.x + 14;
    const int top = address.y + (box.wide ? 6 : 13);
    const auto detail = [&](unsigned row, const char* value, uint16_t color) {
        small.label_left({left, top + static_cast<int>(row) * (line + 3), address.w - 28, line},
                         fitting_prefix(value, address.w - 28, small.font), color);
    };
    if (console_enabled_ && network.online()) {
        detail(0, tr("在同一网络的浏览器里打开", "Open on the same network"), muted);
        auto host = paint;
        if (!box.wide) {
            host.font = FontFace::UiLarge3x;
        }
        const int host_line = Canvas::line_height(host.font);
        host.label_left({left, top + line + 6, address.w - 28, host_line}, "termtank.local", accent);
        char address_text[28];
        std::snprintf(address_text, sizeof(address_text), tr("或 %s", "or %s"), network.ip_address());
        small.label_left({left, top + line + 7 + host_line, address.w - 28, line},
                         address_text, muted);
    } else if (console_enabled_) {
        detail(0, tr("设备未联网", "Offline"), theme.hud_text);
        detail(1, tr("联网后可打开网页控制台", "Connect to Wi-Fi first"), muted);
    } else {
        detail(0, tr("已关闭", "Off"), theme.hud_text);
        detail(1, tr("不广播 termtank.local，也不开网页端口。", "Web access is off."), muted);
        detail(2, tr("Wi-Fi 和联网校时照常工作。", "Wi-Fi and time sync stay on."), muted);
    }

    const auto devices = box.console_devices();
    paint.box(devices, false, false, radius);
    auto devices_text = inset(devices, 12, 0);
    const auto& device_paint = box.wide ? small : paint;
    device_paint.label_left(devices_text, tr("已配对的浏览器", "Paired browsers"), theme.hud_text);
    char count[32];
    std::snprintf(count, sizeof(count), console_enabled_ ? tr("%u 台", "%u") : tr("%u 台 · 保留", "%u saved"), paired_);
    device_paint.label_right(devices_text, count, console_enabled_ ? accent : muted);
}

void NetworkMenu::draw(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
                       std::optional<Pixels> press_start, std::optional<Pixels> pressed,
                       const Features& features, Translation tr) const
{
    const bool keyboard_available = features.keyboard;
    if (page_ == Page::Phone) {
        draw_phone_provisioning(canvas, board, w, h, theme, pressed, provisioning_->view(), keyboard_available,
                                features.standalone_qr, phone_page_, tr);
        return;
    }
    if (page_ == Page::Keyboard && keyboard_available) {
        editor_.draw(canvas, board, w, h, theme, pressed, tr);
        return;
    }

    const NetworkClock& network = *network_;
    const auto box = network_layout(board, w, h, console_supported_ && network_->has_saved_network());
    if (box.compact()) {
        draw_compact(canvas, box, theme, press_start, pressed, tr);
        return;
    }
#ifndef ESP_PLATFORM
    if (control_inspection_active()) {
        describe_controls(box, press_start, pressed, keyboard_available, tr);
    }
#endif
    const auto font = board.ui.compact ? FontFace::UiSmall : FontFace::UiLarge;
    const ControlPainter paint{&canvas, theme, font, pressed};
    const ControlPainter small{&canvas, theme, FontFace::UiCompact, pressed};
    const auto accent = theme.menu_card_active;
    const auto muted = mix565(theme.hud_muted, theme.hud_text, 155);
    const auto danger = theme.slots[COLOR_SLOT_CORAL];
    const int radius = box.panel_radius();
    const auto button = [&](PixelRect area, const char* text, bool active = false, bool disabled = false) {
        auto painter = Canvas::measure(text, font).x > area.w - 8 ? small : paint;
        if (disabled) {
            painter.pressed.reset();
        }
        painter.button(area, text, active, disabled, box.button(area).draw.radius);
    };
    const auto danger_button = [&](PixelRect area, const char* text) {
        button(area, "");
        canvas.round_outline(area, box.button(area).draw.radius, mix565(theme.menu_bg, danger, 96));
        const auto& text_paint = Canvas::measure(text, font).x > area.w - 8 ? small : paint;
        text_paint.label(area, text, hits(area, pressed) ? theme.menu_bg : danger);
    };
    const auto band_help = [&](PixelRect area) {
        const int line = Canvas::line_height(small.font);
        small.label({area.x, area.y, area.w, line}, tr("设备只支持 2.4 GHz", "2.4 GHz only"), muted);
        small.label({area.x, area.y + line + 2, area.w, line}, tr("请确认路由器开了 2.4 GHz", "Enable 2.4 GHz on your router"), muted);
    };

    menu_background(canvas, w, h, theme, box.round);
    const bool console_page = page_ == Page::Console || page_ == Page::ClearPairing;
    button(box.back(), box.round ? console_page ? tr("‹ 控制台", "‹ Console") : tr("‹ 网络", "‹ Wi-Fi") : tr("‹ 返回", "‹ Back"));
    if (!box.round) {
        const auto title = box.title(console_page);
        paint.label(title, console_page ? tr("网页控制台", "Web console") : tr("网络", "Wi-Fi"), accent);
    }
    if (!box.round && !box.wide) {
        button(box.close(), "×");
    }

    if (console_page) {
        draw_console_status(box, paint, small, tr);
        danger_button(box.console_clear(), tr("清除已配对设备", "Unpair all"));
        if (page_ == Page::ClearPairing) {
            canvas.dim_rect({0, 0, w, h}, 165);
            const auto modal = box.modal();
            const int inset_px = box.wide ? 12 : 20;
            paint.box(modal, false, false, 14);
            paint.label_left({modal.x + inset_px, modal.y + 14, modal.w - 2 * inset_px, 33},
                             tr("清除已配对设备？", "Unpair all browsers?"), theme.hud_text);
            char warning[80];
            std::snprintf(warning, sizeof(warning), tr("%u 台浏览器会被移除。", "Paired browsers to remove: %u"), paired_);
            small.label_left({modal.x + inset_px, modal.y + 56, modal.w - 2 * inset_px, 20}, warning, muted);
            small.label_left({modal.x + inset_px, modal.y + 78, modal.w - 2 * inset_px, 20},
                             tr("之后要在鱼缸上重新获取配对码。", "You'll need a new pairing code."), muted);
            button(box.modal_button(0), tr("取消", "Cancel"), true);
            danger_button(box.modal_button(1), tr("清除", "Clear"));
        }
        return;
    }

    const auto card = box.current();
    paint.box(card, false, false, radius);
    const auto status = network.status();
    const auto state = connection_card();
    const bool online = network.online();
    const bool failed = state == ConnectionCard::Failed;
    const int pad = box.wide ? 6 : 16;
    const int title_height = box.wide ? 20 : box.round ? 28 : 35;
    const int card_top = card.y + (box.round ? 3 : box.wide ? 4 : 10);
    const PixelRect card_title{card.x + pad, card_top, card.w - 2 * pad, title_height};
    const FontFace meta_font = small.font;
    const int meta_line = Canvas::line_height(meta_font);
    const PixelRect card_meta{card_title.x, card_title.y + title_height + (box.wide ? 0 : 2), card_title.w, meta_line};
    if (state == ConnectionCard::PhoneFailed) {
        const auto title = box.wide ? tr("配网开启失败", "Setup failed") : tr("手机配网开启失败", "Setup failed");
        small.label_left(card_title, title, danger);
        small.label_left(card_meta, tr("请稍后再试", "Try again later"), muted);
    } else if (state == ConnectionCard::Joining) {
        paint.label_left(card_title, tr("正在连接", "Joining"), accent);
        small.label_left(card_meta, fitting_prefix(network.ssid(), card_meta.w - box.cancel().w, meta_font),
                         theme.hud_text);
        button(box.cancel(), tr("取消", "Cancel"));
    } else if (state == ConnectionCard::Unsaved) {
        paint.label_left(card_title, tr("还没连接网络", "Offline"), theme.hud_text);
        if (error_ == NetworkClockStatus::NetworkNotFound) {
            band_help(card_meta);
        } else if (failed_connection(error_)) {
            small.label_left(card_meta, network_label(error_, tr), danger);
        } else {
            const auto detail = provisioning_ ? (box.wide || box.round ? tr("推荐手机配网", "Try phone setup") : tr("推荐用手机配网，不用在屏幕上打密码", "Use your phone for easier setup"))
                                              : tr("联网后可校时", "Join Wi-Fi to sync time");
            small.label_left(card_meta, detail, muted);
        }
    } else {
        constexpr int bars_width = 24;
        paint.signal({card_title.x, center_y(card_title) - 9, bars_width, 18}, online ? signal_bars(network.rssi()) : 0);
        const int badge_width = box.wide ? 0 : tr.language == Language::English ? 56 : 48;
        const PixelRect name{card_title.x + bars_width + 8, card_title.y,
                             std::min(card_title.w, box.forget(false).x - card_title.x) - bars_width - 10 - badge_width, card_title.h};
        paint.label_left(name, fitting_prefix(network.saved_ssid(), name.w, font), theme.hud_text);
        if (!box.wide) {
            small.label_left({name.x + Canvas::measure(fitting_prefix(network.saved_ssid(), name.w, font), font).x + 8,
                              name.y, badge_width, name.h},
                             online ? tr("已连接", "Online") : failed ? tr("连不上", "Failed") : tr("连接中", "Joining"), online ? accent : muted);
        }
        danger_button(box.forget(failed), tr("忘记", "Forget"));
        if (failed) {
            const auto room = box.retry().x - card_meta.x - 5;
            char detail[64];
            std::snprintf(detail, sizeof(detail), "%s · %s", network_label(status, tr),
                          box.wide || box.round ? tr("10s重试", "Retry in 10s") : tr("每 10 秒自动重试", "Retries every 10s"));
            small.label_left({card_meta.x, card_meta.y, room, meta_line},
                             fitting_prefix(box.wide && tr.language == Language::English ? network_label(status, tr) : detail,
                                            room, meta_font), danger);
            if (status == NetworkClockStatus::NetworkNotFound && !box.wide && !box.round) {
                small.label_left({card_meta.x, card_meta.y + meta_line + 2, card_meta.w, meta_line},
                                 tr("设备只支持 2.4 GHz，请开启路由器 2.4 GHz", "Enable 2.4 GHz on your router"), muted);
            }
            button(box.retry(), tr("重试", "Retry"));
        } else if (online) {
            char address[48];
            std::snprintf(address, sizeof(address), console_enabled_ && !box.wide && !box.round ?
                          "termtank.local · %s" : "%s", network.ip_address());
            small.label_left(card_meta, fitting_prefix(address, box.forget(false).x - card_meta.x - 4, meta_font), muted);
        } else {
            small.label_left(card_meta, tr("连接中", "Joining"), muted);
        }
    }

    if (box.console_entry && !joining_) {
        const auto area = box.console_link();
        const bool down = hits(area, pressed);
        paint.box(area, false, down, radius);
        const auto text = inset(area, box.wide ? 3 : 12, 0);
        if (box.round || box.wide) {
            small.label(text, console_enabled_ ? tr("网页控制台 ON ›", "Console ON ›") : tr("网页控制台 OFF ›", "Console OFF ›"),
                        down ? theme.menu_bg : console_enabled_ ? accent : muted);
        } else {
            paint.label_left(text, tr("网页控制台", "Web console"), down ? theme.menu_bg : theme.hud_text);
            char state[40];
            std::snprintf(state, sizeof(state), console_enabled_ ? tr("ON  已配对 %u 台 ›", "ON · %u paired ›") : tr("OFF  已关闭 ›", "OFF ›"), paired_);
            small.label_right(text, state, down ? theme.menu_bg : console_enabled_ ? accent : muted);
        }
    }

    const auto list = box.list();
    const bool scanning = network.scan_status() == NetworkScanStatus::Scanning;
    const auto results = network.access_points();
    const bool empty = !scanning && results.empty();
    char list_title[64];
    if (scanning) {
        std::snprintf(list_title, sizeof(list_title), "%s", tr("附近网络 · 正在扫描…", "Scanning..."));
    } else if (box.round) {
        std::snprintf(list_title, sizeof(list_title), "%s", tr("附近网络 · 仅 2.4 GHz", "Wi-Fi · 2.4 GHz"));
    } else {
        std::snprintf(list_title, sizeof(list_title), tr("附近网络 · %u · 仅 2.4 GHz", "Wi-Fi (%u) · 2.4 GHz"), static_cast<unsigned>(results.size()));
    }
    auto header = box.list_label();
    const auto heading = fitting_prefix(list_title, header.w, small.font);
    if (box.round) {
        small.label(header, heading, muted);
    } else if (box.wide && failed && status == NetworkClockStatus::NetworkNotFound) {
        small.label_left({header.x, header.y, header.w, header.h / 2}, heading, muted);
        small.label_left({header.x, center_y(header), header.w, header.h / 2}, tr("设备仅支持 2.4 GHz，请确认路由器已开启", "Enable 2.4 GHz on your router"), muted);
    } else {
        small.label_left(header, heading, muted);
    }
    if (!box.round || !empty) {
        button(box.refresh(false), tr("刷新", "Scan"), false, joining_ || scanning);
    }
    const int max_scroll = box.max_scroll(results.size());
    const auto drag = page_ == Page::List && !joining_ ? list_drag(list, press_start, pressed) : std::nullopt;
    const int scroll = std::clamp(scroll_ - drag.value_or(0), 0, max_scroll);
    if (scanning) {
        for (int i = 0; i < std::min(3, box.rows()); ++i) {
            const auto row = box.row(i);
            paint.box(row, false, false, radius);
            paint.signal({row.x + pad, center_y(row) - 8, 22, 16}, 0);
            canvas.round_rect({row.x + pad + 33, center_y(row) - 4, 152 - 16 * i, 8}, 4,
                              mix565(theme.menu_bg, theme.hud_muted, 95));
        }
    } else if (empty) {
        paint.box(list, false, false, radius);
        const int top = list.y + (box.wide ? 6 : box.console_entry ? 4 : 10);
        paint.label({list.x, top, list.w, title_height}, tr("附近没有找到 2.4 GHz 网络", "No 2.4 GHz networks"), theme.hud_text);
        band_help({list.x, top + title_height + (box.console_entry ? 0 : 4), list.w, 2 * meta_line});
        button(box.refresh(true), tr("再扫一次", "Rescan"), true, joining_);
    } else {
        canvas.viewport(list);
        for (int index = 0; index < static_cast<int>(results.size()); ++index) {
            const auto row = box.row(index, scroll);
            if (row.y + row.h <= list.y || row.y >= list.y + list.h) {
                continue;
            }
            const auto& ap = results[index];
            const bool down = !joining_ && !drag && hits(row, pressed) && hits(list, pressed);
            paint.box(row, down, down, radius);
            paint.signal({row.x + pad, center_y(row) - 8, 22, 16}, signal_bars(ap.rssi));
            const bool remembered = ap.name() == network.saved_ssid();
            const char* security = ap.security == NetworkSecurity::Open ? tr("开放", "Open") : tr("加密", "Locked");
            char detail[32];
            std::snprintf(detail, sizeof(detail), remembered ? tr("已保存 · %s", "Saved · %s") : "%s", security);
            const int detail_width = Canvas::measure(detail, small.font).x;
            const PixelRect name{row.x + pad + 33, row.y, row.w - pad * 2 - 41 - detail_width, row.h};
            paint.label_left(name, fitting_prefix(ap.name(), name.w, font), down ? theme.menu_bg : theme.hud_text);
            small.label_right(inset(row, pad, 0), detail, down ? theme.menu_bg : muted);
        }
        canvas.full_view();
        if (max_scroll) {
            const int content = list.h + max_scroll;
            const int height = std::max(10, list.h * list.h / content);
            canvas.round_rect({list.x + list.w - 3, list.y + (list.h - height) * scroll / max_scroll, 3, height},
                              1, muted);
        }
    }
    if (keyboard_available) {
        button(box.manual(), box.round ? tr("手动", "Type") : tr("手动输入", "Manual"), false, joining_);
    }
    button(box.phone(keyboard_available), tr("手机配网 ›", "Phone ›"),
           provisioning_ && !network.has_saved_network() && !joining_, !provisioning_ || joining_);
    if (joining_) {
        canvas.dim_rect(list, 110);
    }

    if (page_ != Page::Forget && page_ != Page::Welcome) {
        return;
    }
    canvas.dim_rect({0, 0, w, h}, 165);
    const auto modal = box.modal();
    const bool welcome = page_ == Page::Welcome;
    paint.box(modal, false, false, 14);
    const int inset_px = box.wide ? 12 : 20;
    const int line = Canvas::line_height(font);
    const auto title_box = PixelRect{modal.x + inset_px, modal.y + inset_px, modal.w - 2 * inset_px, line};
    char title[64];
    std::snprintf(title, sizeof(title), welcome ? tr("已连接 %s", "Joined %s") : tr("忘记 %s？", "Forget %s?"), network.saved_ssid());
    paint.label_left(title_box, fitting_prefix(title, title_box.w, font), welcome ? accent : theme.hud_text);
    const auto body = [&](int index, const char* text, uint16_t color) {
        small.label_left({title_box.x, title_box.y + line + 9 + index * (meta_line + 4), title_box.w, meta_line},
                         fitting_prefix(text, title_box.w, small.font), color);
    };
    if (welcome) {
        body(0, console_enabled_ ? tr("网页控制台", "Web console") : tr("设备地址", "Address"), muted);
        auto host = paint;
        if (!box.wide) {
            host.font = FontFace::UiLarge3x;
        }
        const int host_top = modal.y + box.positions.modal_host_offset;
        const int host_line = Canvas::line_height(host.font);
        host.label_left({title_box.x, host_top, title_box.w, host_line},
                        console_enabled_ ? "termtank.local" : network.ip_address(), accent);
        if (console_enabled_) {
            char address[28];
            std::snprintf(address, sizeof(address), tr("或 %s", "or %s"), network.ip_address());
            small.label_left({title_box.x, host_top + host_line + 6, title_box.w, meta_line}, address, muted);
            if (!box.wide) {
                small.label_left({title_box.x, host_top + host_line + 10 + meta_line, title_box.w, meta_line},
                                 tr("在同一网络的浏览器里打开", "Open on the same network"), muted);
            }
        }
        button(box.modal_button(0, true), tr("知道了", "OK"), true);
    } else {
        body(0, tr("设备会断开网络和网页控制台。", "Wi-Fi and console will disconnect."), muted);
        body(1, tr("再次连接需要重新输入密码。", "You'll need the password again."), muted);
        button(box.modal_button(0), tr("取消", "Cancel"), true);
        danger_button(box.modal_button(1), tr("忘记", "Forget"));
    }
}

NetworkMenu::Navigation NetworkMenu::handle_phone_action(ProvisionNavigation action)
{
    switch (action) {
    case ProvisionNavigation::CloseMenu:
        return Navigation::CloseMenu;
    case ProvisionNavigation::NetworkList:
        provisioning_->close();
        return_from_phone();
        break;
    case ProvisionNavigation::CancelTrial:
        if (provisioning_->cancel()) {
            phone_page_ = ProvisionPage::Code;
        }
        break;
    case ProvisionNavigation::Details:
        phone_page_ = ProvisionPage::Details;
        break;
    case ProvisionNavigation::ShowCode:
        phone_page_ = ProvisionPage::Code;
        break;
    case ProvisionNavigation::Retry:
        phone_page_ = ProvisionPage::RetryCode;
        break;
    case ProvisionNavigation::Restart:
        if (!open_phone()) {
            return_from_phone();
        }
        break;
    case ProvisionNavigation::Stay:
        break;
    }
    return Navigation::Stay;
}

NetworkMenu::Navigation NetworkMenu::release(Pixels start, Pixels end, const BoardProfile& board, int w, int h,
                                             const Features& features)
{
    const bool keyboard_available = features.keyboard;
    if (page_ == Page::Phone) {
        const auto action = phone_provisioning_action(board, w, h, start, end, provisioning_->view(),
                                                      features.standalone_qr, phone_page_);
        return handle_phone_action(action);
    }
    const auto box = network_layout(board, w, h, console_supported_ && network_->has_saved_network());
    if (page_ == Page::Keyboard) {
        if (!keyboard_available) {
            return Navigation::Stay;
        }
        switch (editor_.tap(start, end, board, w, h)) {
        case NetworkEditor::Action::Connect: join(editor_.ssid(), editor_.password(), true); break;
        case NetworkEditor::Action::Back: editor_ = {}; page_ = Page::List; break;
        case NetworkEditor::Action::None: break;
        }
        return Navigation::Stay;
    }
    const auto hit = [&](PixelRect area) {
        const auto geometry = box.button(area);
        return geometry.contains(start) && geometry.contains(end);
    };
    if (box.compact() && (page_ == Page::ClearPairing || page_ == Page::Welcome || page_ == Page::Forget)) {
        if (hit(box.close())) {
            return Navigation::CloseMenu;
        }
        if (hit(box.back())) {
            page_ = page_ == Page::ClearPairing ? Page::Console : Page::List;
            return Navigation::Stay;
        }
    }
    if (page_ == Page::ClearPairing) {
        if (hit(box.modal_button(1))) {
            clear_pairing_ = true;
            page_ = Page::Console;
        } else if (hit(box.modal_button(0))) {
            page_ = Page::Console;
        }
        return Navigation::Stay;
    }
    if (page_ == Page::Console) {
        if (hit(box.back())) {
            page_ = Page::List;
        } else if (!box.round && !box.wide && hit(box.close())) {
            return Navigation::CloseMenu;
        } else if (hit(box.console_toggle())) {
            console_request_ = !console_enabled_;
        } else if (hit(box.console_clear())) {
            page_ = Page::ClearPairing;
        }
        return Navigation::Stay;
    }
    if (page_ == Page::Welcome) {
        if (hit(box.modal_button(0, true))) {
            page_ = Page::List;
        }
        return Navigation::Stay;
    }
    if (page_ == Page::Forget) {
        if (hit(box.modal_button(0))) {
            page_ = Page::List;
        } else if (hit(box.modal_button(1))) {
            const auto result = network_->forget_network();
            last_open_ssid_.fill(0);
            error_ = result == ESP_OK ? NetworkClockStatus::Off : network_->status();
            page_ = Page::List;
            scroll_ = 0;
            if (!compact_square_) {
                network_->scan();
            }
        }
        return Navigation::Stay;
    }
    if (joining_) {
        if (hit(box.cancel())) {
            cancel_join();
        }
        return Navigation::Stay;
    }
    if (hit(box.back())) {
        if (open_networks_) {
            open_networks_ = false;
            return Navigation::Stay;
        }
        close();
        return Navigation::Stay;
    }
    if (!box.round && !box.wide && hit(box.close())) {
        return Navigation::CloseMenu;
    }
    const auto results = network_->access_points();
    const auto list = box.list();
    const int dx = end.x - start.x;
    const int dy = end.y - start.y;
    const bool scanning = network_->scan_status() == NetworkScanStatus::Scanning;
    const bool saved = network_->has_saved_network();
    if (box.compact() && !open_networks_) {
        if (dx * dx + dy * dy >= 24 * 24) {
            return Navigation::Stay;
        }
        if (compact_failure() && hit(box.retry())) {
            if (last_open_ssid_[0] && failed_connection(error_)) {
                join(last_open_ssid_.data(), "", false);
            } else {
                network_->connect_saved();
            }
        } else if (saved && hit(box.forget(false))) {
            page_ = Page::Forget;
        } else if (saved && box.console_entry && hit(box.console_link())) {
            page_ = Page::Console;
        } else if (hit(box.compact_setup(saved))) {
            open_phone();
        } else if (hit(box.open_networks(saved))) {
            open_networks_ = true;
            scroll_ = 0;
            network_->scan();
        }
        return Navigation::Stay;
    }
    const auto count = open_networks_ ? std::count_if(results.begin(), results.end(), is_open_network) : results.size();
    const int max_scroll = box.max_scroll(count);
    if (const auto drag = list_drag(list, start, end)) {
        scroll_ = std::clamp(scroll_ - *drag, 0, max_scroll);
        return Navigation::Stay;
    }
    if (!box.wide && box.back().contains(start.x, start.y) && dy >= 40 && dy > std::abs(dx)) {
        return Navigation::CloseMenu;
    }
    if (dx * dx + dy * dy >= 24 * 24) {
        return Navigation::Stay;
    }
    if (open_networks_) {
        if (hit(box.phone(false))) {
            open_phone();
        } else if (!scanning && hit(box.refresh(count == 0))) {
            scroll_ = 0;
            network_->scan();
        } else if (!scanning && list.contains(start.x, start.y) && list.contains(end.x, end.y)) {
            int index = 0;
            for (const auto& ap : results) {
                if (is_open_network(ap) && hit(box.row(index++, std::clamp(scroll_, 0, max_scroll)))) {
                    last_open_ssid_ = ap.ssid;
                    open_networks_ = false;
                    join(ap.name(), "", false);
                    break;
                }
            }
        }
        return Navigation::Stay;
    }
    const auto card = connection_card();
    const bool failed = card == ConnectionCard::Failed;
    if (box.console_entry && hit(box.console_link())) {
        page_ = Page::Console;
    } else if ((card == ConnectionCard::Saved || failed) && hit(box.forget(failed))) {
        page_ = Page::Forget;
    } else if (failed && hit(box.retry())) {
        network_->connect_saved();
    } else if (!scanning && (hit(box.refresh(false)) || (results.empty() && hit(box.refresh(true))))) {
        scroll_ = 0;
        network_->scan();
    } else if (provisioning_ && hit(box.phone(keyboard_available))) {
        open_phone();
    } else if (keyboard_available && hit(box.manual())) {
        open_credentials(nullptr, keyboard_available);
    } else if (!scanning && list.contains(end.x, end.y)) {
        const int scroll = std::clamp(scroll_, 0, max_scroll);
        for (int index = 0; index < static_cast<int>(results.size()); ++index) {
            const auto row = box.row(index, scroll);
            if (hit(row)) {
                const auto& ap = results[index];
                if (ap.security == NetworkSecurity::Open) {
                    join(ap.name(), "", false);
                } else {
                    open_credentials(&ap, keyboard_available);
                }
                break;
            }
        }
    }
    return Navigation::Stay;
}

}
