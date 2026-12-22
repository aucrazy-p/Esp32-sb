#include "phone_provisioning.h"

#include <array>
#include <cstdio>

#include "layout/phone_layout.h"

#ifdef ESP_PLATFORM
#include "board_profiles.h"
#include "core/features.h"
#endif

namespace tt {
namespace {

#ifdef ESP_PLATFORM
constexpr bool use_standalone_qr = features_for(active_board_profile, {}).standalone_qr;
#endif

constexpr uint16_t paper = 0xffff;
constexpr uint16_t ink = 0x0842;
constexpr uint16_t warning = 0xf62a;
constexpr uint16_t error = 0xfbd0;

void draw_qr(Canvas& canvas, PixelRect area, const ProvisionQr& qr, int module, int quiet_zone = 2)
{
    const int size = (qr.size + 2 * quiet_zone) * module;
    const int left = center_x(area) - size / 2;
    const int top = center_y(area) - size / 2;
    canvas.rect({left, top, size, size}, paper);
    for (int y = 0; y < qr.size; ++y) {
        int x = 0;
        while (x < qr.size) {
            if (!qr.dark(x, y)) {
                ++x;
                continue;
            }
            const int start = x++;
            while (x < qr.size && qr.dark(x, y)) {
                ++x;
            }
            canvas.rect({left + (start + quiet_zone) * module, top + (y + quiet_zone) * module, (x - start) * module, module}, ink);
        }
    }
}

void check_mark(Canvas& canvas, Pixels middle, uint16_t color)
{
    const Pixels knee{middle.x - 2, middle.y + 4};
    canvas.line({middle.x - 6, middle.y}, knee, color);
    canvas.line(knee, {middle.x + 5, middle.y - 4}, color);
}

void progress_bar(Canvas& canvas, PixelRect area, int elapsed, const ThemePalette& theme)
{
    canvas.round_rect(area, 3, theme.menu_card_bg);
    area.w = area.w * std::clamp(elapsed, 0, 30) / 30;
    canvas.round_rect(area, 3, theme.menu_card_active);
}

enum class StandalonePhonePage { Code, Details, Connecting, Connected, Failed, TimedOut };

StandalonePhonePage standalone_page(ProvisionState state, ProvisionPage page)
{
    switch (state) {
    case ProvisionState::Connecting: return StandalonePhonePage::Connecting;
    case ProvisionState::Connected: return StandalonePhonePage::Connected;
    case ProvisionState::TimedOut: return StandalonePhonePage::TimedOut;
    case ProvisionState::Failed:
        if (page == ProvisionPage::Code) {
            return StandalonePhonePage::Failed;
        }
        break;
    default:
        break;
    }
    return page == ProvisionPage::Details ? StandalonePhonePage::Details : StandalonePhonePage::Code;
}

bool code_available(const ProvisionView& view)
{
    return view.qr.size && view.state != ProvisionState::Closing;
}

void draw_standalone(Canvas& canvas, const layout::StandalonePhoneLayout& box, const ThemePalette& theme,
                     std::optional<Pixels> pressed, const ProvisionView& view, ProvisionPage page, Translation tr)
{
    using enum StandalonePhonePage;
    const auto screen = standalone_page(view.state, page);
    const ControlPainter paint{&canvas, theme, FontFace::UiSmall, pressed};
    const auto text = theme.hud_text;
    const auto accent = theme.menu_card_active;
    const auto muted = mix565(theme.hud_muted, text, 155);
    const auto button = [&](ControlGeometry geometry, const char* id, const char* label,
                            bool active = false, bool enabled = true) {
#ifdef ESP_PLATFORM
        static_cast<void>(id);
#else
        describe_control({id, label, geometry, true, enabled});
#endif
        auto painter = paint;
        if (!enabled) {
            painter.pressed.reset();
        }
        painter.button(geometry.draw.area, label, active, !enabled, geometry.draw.radius);
    };
    const auto line = [&](PixelRect area, int index, int count, std::string_view label, uint16_t color,
                          bool left = false) {
        const int height = area.h / count;
        const PixelRect row{area.x, area.y + index * height, area.w, height};
        label = fitting_prefix(label, row.w, paint.font);
        if (left) {
            paint.label_left(row, label, color);
        } else {
            paint.label(row, label, color);
        }
    };

    canvas.full_view();
    canvas.clear(theme.menu_bg);
    button(box.back(screen == Code), "phone.back", screen == Code ? tr("结束配网", "Exit") : tr("‹ 返回", "‹ Back"));
    if (screen == Code) {
        constexpr int quiet_zone = 4;
        const auto area = box.qr_area(view.qr.size);
        const int modules = view.qr.size + 2 * quiet_zone;
        const int module = std::min(area.w, area.h) / modules;
        if (code_available(view) && module > 0) {
            draw_qr(canvas, area, view.qr, module, quiet_zone);
#ifndef ESP_PLATFORM
            const int size = modules * module;
            const PixelRect code{center_x(area) - size / 2, center_y(area) - size / 2, size, size};
            describe_control({"phone.qr_code", view.joined ? kProvisionUrl : "Wi-Fi",
                              {{code, 0}, {code, 0}, {}}, true, false, true});
#endif
        } else {
            paint.label(box.content(), view.state == ProvisionState::Closing ? tr("正在关闭热点", "Stopping hotspot") : tr("正在开启热点…", "Starting hotspot..."), accent);
        }
        const auto details = box.details();
        const auto step = view.joined ? tr("2 打开网页", "2 Open page") : tr("1 扫码入网", "1 Scan QR");
        if (code_available(view)) {
#ifndef ESP_PLATFORM
            describe_control({"phone.details", step, details, true, true});
#endif
            const auto area = details.draw.area;
            const bool down = pressed && details.contains(*pressed);
            paint.box(area, true, down, details.draw.radius);
            paint.label({area.x, area.y + 6, area.w, 24}, step, down ? theme.menu_bg : accent);
            paint.label({area.x, area.y + 30, area.w, 24}, tr("查看详情 ›", "Details ›"), down ? theme.menu_bg : text);
        } else {
            button(details, "phone.details", tr("请稍候", "Please wait"), false, false);
        }
        return;
    }

    button(box.close(), "phone.close", "×");
    const auto content = box.content();
    switch (screen) {
    case Details: {
        paint.label(box.title(), view.joined ? tr("打开配网页", "Open setup") : tr("加入热点", "Join Wi-Fi"), accent);
        const auto details = box.details_text();
        char info[48];
        if (view.joined) {
            line(details, 0, 4, tr("手机已连接热点", "Phone connected"), accent);
            line(details, 1, 4, tr("未弹出网页请打开", "If needed, open"), text);
            line(details, 2, 4, "192.168.4.1", accent);
        } else {
            std::snprintf(info, sizeof(info), tr("热点  %s", "Wi-Fi  %s"), view.hotspot.data());
            line(details, 0, 4, info, text);
            std::snprintf(info, sizeof(info), tr("密码  %s", "Key  %s"), view.password.data());
            line(details, 1, 4, info, text);
            line(details, 2, 4, tr("加入后选 2.4 GHz Wi-Fi", "Then choose 2.4 GHz Wi-Fi"), muted);
        }
        std::snprintf(info, sizeof(info), tr("%02d:%02d 后关闭热点", "Closes in %02d:%02d"), view.remaining / 60, view.remaining % 60);
        line(details, 3, 4, info, muted);
        button(box.show_code(), "phone.qr", tr("显示二维码", "Show QR"), true);
        button(box.finish(), "phone.action", tr("结束配网", "Exit"));
        break;
    }
    case Connecting:
        paint.label(box.title(), tr("正在连接", "Joining"), accent);
        line(content, 0, 2, view.target.data(), text);
        line(content, 1, 2, view.associated ? tr("正在获取地址…", "Getting IP...") : tr("正在验证网络密码…", "Checking password..."), muted);
        button(box.action(), "phone.action", tr("取消连接", "Cancel"), true);
        break;
    case Connected:
        paint.label(box.title(), tr("连接成功", "Connected"), accent);
        line(content, 0, 3, view.target.data(), text);
        line(content, 1, 3, "termtank.local/console/", accent);
        line(content, 2, 3, tr("手机请切回原来的网络", "Reconnect your phone"), muted);
        button(box.action(), "phone.action", tr("完成", "Done"), true);
        break;
    case Failed:
        paint.label(box.title(), tr("连接失败", "Failed"), accent);
        line(content, 0, 2, view.target.data(), text);
        line(content, 1, 2, provisioning_failure_text(view.failure, tr), error);
        button(box.action(), "phone.action", tr("重试", "Retry"), true);
        break;
    case TimedOut:
        paint.label(box.title(), tr("配网已结束", "Setup ended"), accent);
        paint.label(content, tr("等待时间已结束", "Setup timed out"), muted);
        button(box.action(), "phone.restart", tr("重新开始", "Restart"), true);
        break;
    case Code:
        break;
    }
}

ProvisionNavigation standalone_action(const layout::StandalonePhoneLayout& box, Pixels start, Pixels end,
                                      const ProvisionView& view, ProvisionPage page)
{
    using enum StandalonePhonePage;
    using Navigation = ProvisionNavigation;
    const auto screen = standalone_page(view.state, page);
    const auto hit = [&](ControlGeometry geometry) { return geometry.contains(start) && geometry.contains(end); };
    const auto back = box.back(screen == Code);
    const int dx = end.x - start.x;
    const int dy = end.y - start.y;
    if (screen != Code && back.contains(start) && dy >= 40 && dy > std::abs(dx)) {
        return Navigation::CloseMenu;
    }
    if (dx * dx + dy * dy >= 24 * 24) {
        return Navigation::Stay;
    }
    if (hit(back)) {
        if (screen == Details) {
            return view.state == ProvisionState::Failed ? Navigation::Retry : Navigation::ShowCode;
        }
        return Navigation::NetworkList;
    }
    if (screen == Code) {
        return code_available(view) && hit(box.details()) ? Navigation::Details : Navigation::Stay;
    }
    if (hit(box.close())) {
        return Navigation::CloseMenu;
    }
    if (screen == Details) {
        if (hit(box.show_code())) {
            return view.state == ProvisionState::Failed ? Navigation::Retry : Navigation::ShowCode;
        }
        return hit(box.finish()) ? Navigation::NetworkList : Navigation::Stay;
    }
    if (!hit(box.action())) {
        return Navigation::Stay;
    }
    switch (screen) {
    case Connecting: return Navigation::CancelTrial;
    case Connected: return Navigation::NetworkList;
    case Failed: return Navigation::Retry;
    case TimedOut: return Navigation::Restart;
    default: return Navigation::Stay;
    }
}

}

void draw_phone_provisioning(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
                             std::optional<Pixels> pressed, const ProvisionView& view, bool keyboard_available,
                             bool standalone_qr, ProvisionPage page, Translation tr)
{
#ifdef ESP_PLATFORM
    standalone_qr = use_standalone_qr;
#endif
    if (standalone_qr) {
        draw_standalone(canvas, {w, h}, theme, pressed, view, page, tr);
        return;
    }
    const auto box = layout::phone(board, w, h);
    const auto& positions = box.positions;
    const auto at = [&](PixelRect position) { return box.area(position); };
    const FontFace font = board.ui.compact ? FontFace::UiSmall : FontFace::UiLarge;
    const ControlPainter paint{&canvas, theme, font, pressed};
    const ControlPainter small{&canvas, theme, FontFace::UiCompact, pressed};
    const auto accent = theme.menu_card_active;
    const auto muted = mix565(theme.hud_muted, theme.hud_text, 140);
    const auto text = theme.hud_text;
    const bool connecting = view.state == ProvisionState::Connecting;
    const bool connected = view.state == ProvisionState::Connected;
    const bool result = connected || connecting;
    const bool failed = view.state == ProvisionState::Failed;
    const char* fallback = !keyboard_available ? tr("‹ 网络列表", "‹ Networks") :
                           box.wide || box.round ? tr("屏幕上选网络 ›", "On device ›") : tr("直接在屏幕上选网络 ›", "Set up on device ›");
    const char* action = connecting ? tr("取消", "Cancel") : connected ? tr("完成", "Done") : fallback;
    const auto back = box.back(view.state);
    const auto close = box.close();
    const auto action_geometry = box.action(view.state);
    const auto button = [&](ControlGeometry geometry, const char* label, bool active = false) {
        small.button(geometry.draw.area, label, active, false, geometry.draw.radius);
    };
#ifndef ESP_PLATFORM
    if (control_inspection_active()) {
        describe_control({"phone.back", box.round ? tr("‹ 手机配网", "‹ Phone setup") : tr("‹ 返回", "‹ Back"), back});
        describe_control({"phone.close", "×", close});
        describe_control({"phone.action", action, action_geometry});
        if (view.state == ProvisionState::TimedOut) {
            describe_control({"phone.restart", tr("重新开启热点", "Restart hotspot"), box.restart()});
        }
    }
#endif
    char clock[48]{};
    char password[24]{};
    if (view.password[0]) {
        std::snprintf(password, sizeof(password), tr("密码 %s", "Key %s"), view.password.data());
    }

    canvas.full_view();
    canvas.clear(theme.menu_bg);
    if (box.round) {
        const int diameter = std::min(w, h) - 4;
        canvas.round_outline({(w - diameter) / 2, (h - diameter) / 2, diameter, diameter}, diameter / 2,
                             mix565(theme.menu_bg, theme.hud_muted, 145));
        button(back, tr("‹ 手机配网", "‹ Phone setup"), true);
    } else {
        button(back, tr("‹ 返回", "‹ Back"));
        const auto title = at(result ? positions.result_title : positions.title);
        if (box.wide) {
            small.label_left(title, tr("手机配网", "Phone setup"), accent);
        } else {
            paint.label(title, tr("手机配网", "Phone setup"), accent);
        }
    }
    button(close, "×");

    if (view.state == ProvisionState::TimedOut) {
        const std::string_view cause = view.reason == ProvisionExit::SessionLimit
            ? tr("已开启 30 分钟，热点已自动关闭", "30-minute limit reached") : tr("15 分钟没有操作，热点已自动关闭", "Idle for 15 minutes");
        const auto& timeout = positions.timeout;
        if (box.wide) {
            paint.label_left(at(timeout.heading), tr("热点已关闭", "Hotspot off"), warning);
            small.label_left(at(timeout.reason), cause, text);
            small.label_left(at(timeout.hint), tr("重新开启后请扫新二维码", "Restart and scan the new code"), muted);
        } else {
            if (!box.round) {
                paint.box(at(positions.card));
            }
            paint.label(at(timeout.icon), "!", warning);
            paint.label(at(timeout.heading), tr("热点已关闭", "Hotspot off"), text);
            small.label(at(timeout.reason), cause, text);
            small.label(at(timeout.hint), tr("重新开启后请扫新二维码", "Restart and scan the new code"), muted);
        }
        button(box.restart(), tr("重新开启热点", "Restart hotspot"), true);
        button(action_geometry, fallback);
        return;
    }

    if (result) {
        const auto& page = positions.result;
        const auto target = at(page.target);
        if (box.wide) {
            paint.label_left(at(page.heading), connected ? tr("已连上", "Connected") : tr("正在连接", "Joining"), accent);
            paint.label_left(target, fitting_prefix(view.target.data(), target.w, font), text);
            if (connected) {
                const ControlPainter host{&canvas, theme, FontFace::UiLarge3x, pressed};
                host.label_left(at(page.address), "termtank.local", text);
                small.label_left(at(page.ip), view.ip.data(), muted);
            } else {
                small.label_left(at(page.steps[0]), view.associated
                    ? tr("1 收到密码  2 已连路由  3 获取地址", "1 Password  2 Joined  3 IP") : tr("1 收到密码  2 正在连路由  3 获取地址", "1 Password  2 Joining  3 IP"), text);
                progress_bar(canvas, at(page.progress), view.elapsed, theme);
            }
            small.label_right(at(page.password), password, muted);
        } else {
            const auto card = at(page.card);
            const int card_radius = box.round ? 18 : 8;
            paint.box(card, false, false, card_radius);
            if (connected) {
                canvas.round_outline(card, card_radius, accent);
            }
            paint.label(at(page.heading), connected ? tr("已连上", "Connected") : tr("手机发来的网络", "Joining"), accent);
            paint.label(target, fitting_prefix(view.target.data(), target.w, font), text);
            if (connected) {
                const ControlPainter host{&canvas, theme, FontFace::UiLarge3x, pressed};
                small.label(at(page.console), tr("网页控制台", "Web console"), muted);
                host.label(at(page.address), "termtank.local", text);
                small.label(at(page.ip), view.ip.data(), muted);
                small.label(at(page.switch_network), tr("手机连回这个 Wi-Fi 后打开", "Rejoin this Wi-Fi on your phone"), muted);
            } else {
                small.label(at(page.steps[0]), tr("1 收到网络名和密码", "1 Details received"), accent);
                small.label(at(page.steps[1]), view.associated ? tr("2 已连接路由器", "2 Connected") : tr("2 正在连接路由器", "2 Connecting"), accent);
                small.label(at(page.steps[2]), tr("3 获取地址", "3 Getting IP"), view.associated ? accent : muted);
                progress_bar(canvas, at(page.progress), view.elapsed, theme);
            }
            small.label(at(page.password), password, muted);
        }
        if (connecting) {
            std::snprintf(clock, sizeof(clock), tr("%d / 30 秒", "%d / 30s"), view.elapsed);
        } else if (view.reason == ProvisionExit::Finished) {
            std::snprintf(clock, sizeof(clock), "%s", tr("热点已关闭", "Hotspot off"));
        } else {
            std::snprintf(clock, sizeof(clock), tr("热点 %d 秒后关闭", "Closes in %ds"), view.remaining);
        }
        const auto status = at(page.countdown);
        if (box.wide) {
            small.label_left(status, clock, connecting ? muted : warning);
        } else {
            small.label(status, clock, connecting ? muted : warning);
        }
        button(action_geometry, action, connected);
        return;
    }

    if (!box.round && !box.wide) {
        paint.box(at(positions.card));
    }
    if (!view.qr.size || view.state == ProvisionState::Closing) {
        const auto message = at(positions.opening);
        paint.label(message, view.state == ProvisionState::Closing ? tr("正在关闭热点", "Stopping hotspot") : tr("正在扫描并开启热点", "Starting hotspot..."), accent);
        button(action_geometry, fallback);
        return;
    }

    const auto qr = box.qr();
    draw_qr(canvas, qr, view.qr, view.joined && !box.wide ? 6 : 5);
    const auto name = at(positions.hotspot);
    small.box(name, view.joined);
    small.label(name, view.joined ? "192.168.4.1" : view.hotspot.data(), view.joined ? accent : text);
    const auto secret = at(positions.secret);
    small.label(secret, password, muted);

    const std::array<const char*, 3> steps{
        view.joined ? tr("已加入热点", "Joined") : tr("扫码加入", "Scan to join"),
        tr("打开配网页", "Open setup"),
        failed ? provisioning_failure_text(view.failure, tr) : tr("在手机上选网络", "Pick Wi-Fi"),
    };
    for (unsigned i = 0; i < steps.size(); ++i) {
        const bool selected = view.joined ? i == 1 : i == 0;
        const bool bad = failed && i == 2;
        if (box.wide || box.round) {
            const auto step = box.step(i);
            small.box(step, selected, false, 14);
            const std::string_view label = bad && view.failure == ProvisionFailure::NotFound ? tr("找不到网络", "Not found") : steps[i];
            auto label_area = step;
            if (view.joined && i == 0) {
                check_mark(canvas, {step.x + 13, center_y(step)}, accent);
                label_area.x += 20;
                label_area.w -= 20;
            }
            small.label(label_area, fitting_prefix(label, label_area.w - 8, small.font), bad ? error : selected ? accent : text);
            continue;
        }
        const auto index = box.step(i);
        const char digit[]{static_cast<char>('1' + i), '\0'};
        canvas.round_rect(index, 15, selected ? accent : theme.menu_card_bg);
        if (view.joined && i == 0) {
            check_mark(canvas, {center_x(index), center_y(index)}, accent);
        } else {
            small.label(index, bad ? "!" : digit, selected ? theme.menu_bg : text);
        }
        const auto label = box.step_text(positions.step_label, i);
        small.label_left(label, fitting_prefix(steps[i], label.w, small.font), bad ? error : selected ? accent : text);
        const std::array<const char*, 3> help{
            view.joined ? tr("第 1 步已完成", "Phone connected") : tr("相机扫码或手动输入密码", "Scan or type the key"),
            view.joined ? tr("没弹出就扫左边的码", "Or scan the code") : tr("没弹出就访问 192.168.4.1", "Or go to 192.168.4.1"),
            failed ? tr("请在手机上重试", "Retry on your phone") : tr("输完密码鱼缸自动连接", "Enter your password"),
        };
        const auto detail = box.step_text(positions.step_detail, i);
        small.label_left(detail, fitting_prefix(help[i], detail.w, small.font), muted);
    }

    const char* countdown = view.joined ? tr("%u 台手机 · %02d:%02d 后关闭", "Joined %u · %02d:%02d left") : tr("等待手机 · %02d:%02d 后关闭", "Waiting · %02d:%02d left");
    if (view.joined) {
        std::snprintf(clock, sizeof(clock), countdown, view.phones, view.remaining / 60, view.remaining % 60);
    } else {
        std::snprintf(clock, sizeof(clock), countdown, view.remaining / 60, view.remaining % 60);
    }
    const auto status = at(positions.countdown);
    if (failed && !box.wide && !box.round) {
        const auto target = at(positions.failed_target);
        small.label_left(target, fitting_prefix(view.target.data(), target.w, small.font), error);
        small.label_right(at(positions.failed_countdown), clock, warning);
    } else {
        small.label(status, clock, warning);
    }
    if (failed && view.failure == ProvisionFailure::NotFound && (box.wide || box.round)) {
        const auto hint = at(positions.band_hint);
        small.label(hint, tr("仅支持 2.4 GHz", "2.4 GHz only"), error);
    }
    button(action_geometry, fallback);
}

ProvisionNavigation phone_provisioning_action(const BoardProfile& board, int w, int h, Pixels start, Pixels end,
                                              const ProvisionView& view, bool standalone_qr, ProvisionPage page)
{
#ifdef ESP_PLATFORM
    standalone_qr = use_standalone_qr;
#endif
    if (standalone_qr) {
        return standalone_action({w, h}, start, end, view, page);
    }
    const auto state = view.state;
    const auto box = layout::phone(board, w, h);
    const int dx = end.x - start.x;
    const int dy = end.y - start.y;
    if (box.back(state).contains(start) && dy >= 40 && dy > std::abs(dx)) {
        return ProvisionNavigation::CloseMenu;
    }
    if (dx * dx + dy * dy >= 24 * 24) {
        return ProvisionNavigation::Stay;
    }
    const auto hit = [&](ControlGeometry geometry) {
        return geometry.contains(start) && geometry.contains(end);
    };
    if (hit(box.close())) {
        return ProvisionNavigation::CloseMenu;
    }
    if (hit(box.back(state))) {
        return ProvisionNavigation::NetworkList;
    }
    if (state == ProvisionState::TimedOut && hit(box.restart())) {
        return ProvisionNavigation::Restart;
    }
    if (hit(box.action(state))) {
        return state == ProvisionState::Connecting ? ProvisionNavigation::CancelTrial : ProvisionNavigation::NetworkList;
    }
    return ProvisionNavigation::Stay;
}

}
