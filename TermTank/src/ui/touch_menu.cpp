#include "touch_menu.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string_view>

#include "control_layout.h"
#include "control_shape.h"
#include "layout/compact_menu.h"
#include "layout/menu_layout.h"
#include "render/creatures.h"

namespace tt {

enum class TouchMenu::Action : unsigned {
    None, Close, Tab, Species, Group, Detail, Back, Archive, AddFish, RemoveFish, Unlock,
    AddWeed, RemoveWeed, TrimWeeds, Theme, Setting, OpenPage, OpenNetwork, ChooseLanguage, ApplyZone, CancelZone
};

struct TouchMenu::Selection {
    Action action{};
    unsigned index{};
    int direction{};

    bool operator==(const Selection&) const = default;
};

namespace {

constexpr std::string_view prism_exit_hint = "长按投喂 1s 退出棱镜";
constexpr std::string_view prism_exit_hint_en = "Hold Feed 1s to exit";

enum SettingId : unsigned {
    Clock, Prism, TimeSync, Sonar, MirrorHorizontal, MirrorVertical, Viewport, Hour, Minute, TimeZone, Brightness,
    SmartNight
};

constexpr std::array brightness_labels{"低", "中", "高", "自动"};
constexpr std::array brightness_en{"Low", "Med", "High", "Auto"};
constexpr uint32_t seconds_per_day = 24 * 60 * 60;
constexpr double release_confirmation_seconds = 3.0;
constexpr std::array tabs_en{"Tank", "Decor", "System"};
constexpr std::array tab_labels{"生物", "造景", "系统"};
constexpr std::array species_short{
    "银鱼", "灯鱼", "神仙", "蝠鲼", "螃蟹", "水母", "海龟", "河豚", "海马", "潜艇", "花园鳗", "灯笼鱼",
};
constexpr std::array short_names_en{
    "Minnow", "Tetra", "Angel", "Manta", "Crab", "Jelly", "Turtle", "Puffer", "Seahorse", "Sub", "Eel", "Angler",
};
constexpr std::array themes_en{"Neon", "Terminal", "Ocean", "Amber"};
static_assert(species_short.size() == SPECIES_COUNT);
constexpr unsigned strip_slots = 3;
constexpr unsigned strip_groups = (SPECIES_COUNT + strip_slots - 1) / strip_slots;
constexpr int minutes_per_day = 24 * 60;

void format_clock(char* buffer, size_t size, std::optional<unsigned> minutes)
{
    if (minutes) {
        const unsigned at = *minutes % minutes_per_day;
        std::snprintf(buffer, size, "%02u:%02u", at / 60, at % 60);
    } else {
        std::snprintf(buffer, size, "--:--");
    }
}

unsigned cycle(unsigned index, unsigned count, int direction)
{
    return (index + (direction < 0 ? count - 1 : 1)) % count;
}

unsigned count_species(const Ecosystem& ecosystem, SpeciesId species)
{
    return std::ranges::count_if(ecosystem.fish(), [species](const Fish& fish) {
        return fish.species == species;
    });
}

const Fish* fish_at(const Ecosystem& ecosystem, SpeciesId species, unsigned index)
{
    for (const Fish& fish : ecosystem.fish()) {
        if (fish.species == species && index-- == 0) {
            return &fish;
        }
    }
    return nullptr;
}

void draw_wrapped(Language language, const ControlPainter& paint, PixelRect area, std::string_view text,
                  uint16_t color, bool centered = true)
{
    if (!paint.canvas) {
        return;
    }
    const int height = Canvas::line_height(paint.font);
    while (!text.empty() && area.h >= height) {
        if (const auto first = text.find_first_not_of(' '); first != std::string_view::npos) {
            text.remove_prefix(first);
        } else {
            break;
        }
        auto rest = text;
        std::string_view part;
        int width = 0;
        while (!rest.empty()) {
            const int advance = Canvas::advance(Canvas::next_codepoint(rest), paint.font);
            if (width + advance > area.w && !part.empty()) {
                break;
            }
            width += advance;
            part = text.substr(0, text.size() - rest.size());
        }
        // Keep English words together, but allow long unbroken labels to use the full line.
        if (language == Language::English && part.size() < text.size() &&
            part.back() != ' ' && text[part.size()] != ' ') {
            const auto space = part.rfind(' ');
            if (space != std::string_view::npos && space > 0) {
                part = part.substr(0, space);
            }
        }
        if (centered) {
            paint.label({area.x, area.y, area.w, height}, part, color);
        } else {
            paint.label_left({area.x, area.y, area.w, height}, part, color);
        }
        text.remove_prefix(part.size());
        area.y += height;
        area.h -= height;
    }
}

}

struct TouchMenu::View {
    const TouchMenu& menu;
    MenuLayout box;
    const Ecosystem& ecosystem;
    const Settings& settings;
    std::optional<unsigned> local_minutes;
    const NetworkClock& network;
    ControlPainter paint;
    std::optional<Pixels> start;
    std::optional<Pixels> end;
    const Translation tr{settings.language};
    Selection selection{};
    Selection release_selection{};

    const BoardProfile& board() const { return box.scale.board; }
#ifdef ESP_PLATFORM
    bool compact() const { return MenuLayout::compact; }
#else
    bool compact() const { return board().ui.compact; }
#endif
    uint16_t accent() const { return paint.theme.menu_card_active; }
    uint16_t gold() const { return paint.theme.slots[COLOR_SLOT_GOLD]; }
    uint16_t muted() const { return mix565(paint.theme.hud_muted, paint.theme.hud_text, 156); }
    uint16_t ink(bool down, uint16_t color) const { return down ? paint.theme.menu_bg : color; }
#ifndef ESP_PLATFORM
    std::string_view control_id(Action action, unsigned index, int direction) const
    {
        constexpr std::array tabs{"menu.tab.biology", "menu.tab.scape", "menu.tab.system"};
        constexpr std::array slots{"biology.slot.0", "biology.slot.1", "biology.slot.2"};
        constexpr std::array themes{"scape.theme.0", "scape.theme.1", "scape.theme.2", "scape.theme.3"};
        constexpr std::array brightness{"system.brightness.low", "system.brightness.medium",
                                        "system.brightness.high", "system.brightness.auto"};
        switch (action) {
        case Action::ApplyZone: return "clock.timezone_apply";
        case Action::CancelZone: return "clock.timezone_cancel";
        case Action::ChooseLanguage: return index ? "language.en" : "language.zh";
        case Action::Close: return "menu.close";
        case Action::Back: return "menu.back";
        case Action::Tab: return tabs[index];
        case Action::Species:
            return direction == 0 ? slots[index % strip_slots] : direction < 0 ? "biology.previous" : "biology.next";
        case Action::Group: return "biology.group_next";
        case Action::Detail: return "biology.specimen";
        case Action::Archive: return direction < 0 ? "archive.previous" : "archive.next";
        case Action::AddFish: return "biology.add";
        case Action::RemoveFish: return "biology.release";
        case Action::Unlock: return "biology.unlock";
        case Action::RemoveWeed: return "scape.weed.remove";
        case Action::AddWeed: return "scape.weed.add";
        case Action::TrimWeeds: return "scape.weed.trim";
        case Action::Theme: return themes[index];
        case Action::OpenPage:
            switch (static_cast<Page>(index)) {
            case Page::LanguagePicker: return "system.language";
            case Page::Biology: return "menu.tab.biology";
            case Page::Scape: return "menu.tab.scape";
            case Page::System: return "menu.tab.system";
            case Page::Themes: return "scape.themes";
            case Page::Brightness: return "system.brightness";
            case Page::Clock: return "system.clock";
            case Page::Prism: return "system.prism";
            case Page::Hour: return "clock.hour";
            case Page::Minute: return "clock.minute";
            case Page::TimeZone: return "clock.timezone";
            case Page::PrismViewport: return "prism.viewport";
            default: return {};
            }
        case Action::OpenNetwork: return index == TimeSync ? "clock.time_sync" : "system.network";
        case Action::Setting: break;
        case Action::None: return {};
        }
        switch (static_cast<SettingId>(index)) {
        case Clock: return menu.page_ == Page::Clock ? "clock.enabled" : "system.clock_enabled";
        case Prism: return menu.page_ == Page::Prism ? "prism.enabled" : "system.prism_enabled";
        case TimeSync: return "clock.time_sync";
        case SmartNight: return "clock.smart_night";
        case Sonar: return "system.sonar";
        case MirrorHorizontal: return "prism.mirror_h";
        case MirrorVertical: return "prism.mirror_v";
        case Viewport: return direction < 0 ? "prism.viewport_down" : "prism.viewport_up";
        case Hour: return direction < 0 ? "clock.hour_down" : "clock.hour_up";
        case Minute: return direction < 0 ? "clock.minute_down" : "clock.minute_up";
        case TimeZone: return direction < 0 ? "clock.timezone_down" : "clock.timezone_up";
        case Brightness: return box.round ? "system.brightness.cycle" : brightness[direction];
        }
        return {};
    }

    void inspect(ControlShape draw, ControlShape hit, Action action, unsigned index, int direction,
                 std::string_view label = {}, bool enabled = true) const
    {
        if (!control_inspection_active()) {
            return;
        }
        const auto id = control_id(action, index, direction);
        if (!id.empty()) {
            describe_control({.id = id, .label = label, .geometry = {draw, hit, {}}, .enabled = enabled});
        }
    }

    void landmark(std::string_view id, PixelRect area, std::string_view label = {}, int radius = 0) const
    {
        if (control_inspection_active()) {
            describe_control({.id = id, .label = label, .geometry = {{area, radius}, {area, radius}, {}},
                              .enabled = false, .landmark = true});
        }
    }
#endif

    bool match(ControlShape hit, Action action, unsigned index, int direction)
    {
        if (start && end) {
            const bool ends_here = hit.contains(*end);
            if ((box.wide || ends_here) && hit.contains(*start)) {
                selection = {action, index, direction};
            }
            if (box.wide && ends_here) {
                release_selection = {action, index, direction};
            }
        }
        return paint.pressed && hit.contains(*paint.pressed);
    }

    bool bind(ControlShape draw, ControlShape hit, Action action, unsigned index = 0, int direction = 0,
              [[maybe_unused]] std::string_view label = {})
    {
#ifndef ESP_PLATFORM
        inspect(draw, hit, action, index, direction, label);
#else
        (void)draw;
#endif
        return match(hit, action, index, direction);
    }

    bool bind(PixelRect area, int radius, Action action, unsigned index = 0, int direction = 0,
              std::string_view label = {})
    {
        const ControlShape shape{area, radius};
        return bind(shape, shape, action, index, direction, label);
    }

    void button(PixelRect area, std::string_view label, Action action, unsigned index = 0,
                int direction = 0, bool active = false, bool dim = false, int radius = 0, bool large = false)
    {
        const ControlShape shape{area, radius ? radius : box.radius()};
#ifndef ESP_PLATFORM
        const bool enabled = !dim || action == Action::AddFish || action == Action::Unlock || action == Action::TrimWeeds;
        inspect(shape, shape, action, index, direction, label, enabled);
#endif
        match(shape, action, index, direction);
        auto painter = paint;
        if (large) {
            painter.font = compact() ? FontFace::UiSmall : FontFace::UiLarge3x;
        }
        painter.button(shape.area, label, active, dim, shape.radius);
    }

    void led(PixelRect area, SettingId setting, bool on, std::string_view label, int radius = 0, bool compact = false)
    {
        const ControlShape shape{area, radius ? radius : box.radius()};
        bind(shape, shape, Action::Setting, setting, 0, label);
        paint.led_button(shape.area, label, on, shape.radius, compact);
    }

    void panel(PixelRect area, int radius = 0)
    {
        paint.box(area, false, false, radius ? radius : box.radius());
    }

    void number(PixelRect area, std::string_view value, uint16_t color) const
    {
        auto painter = paint;
        painter.font = compact() ? FontFace::UiSmall : FontFace::UiLarge3x;
        painter.label(area, value, color);
    }

    void specimen(const SpeciesDef& species, PixelRect area, bool unlocked, bool down, bool glow = true) const
    {
        if (!paint.canvas) {
            return;
        }
        if (species.is_hidden_egg && !unlocked) {
            number(area, "?", ink(down, gold()));
            return;
        }
        const auto face = box.compact_square || compact() ? FontFace::EcoSmall : FontFace::EcoLarge;
        const float time = static_cast<float>(std::fmod(ecosystem.elapsed(), 120.0));
        const auto color = [&](uint16_t value) { return ink(down, unlocked ? value : muted()); };
        const CreatureColors colors{
            .body = color(paint.theme.slots[species.color_slot]),
            .accent = color(paint.theme.slots[species.accent_slot]),
            .detail = color(paint.theme.hud_text),
            .eye = color(paint.theme.hud_text),
            .alpha = unlocked || down ? 255u : 160u,
            .sand = color(paint.theme.sand_color),
        };
        draw_specimen(*paint.canvas, area, species.id, colors, face, time, glow && unlocked && !down);
    }

    void battery_readout(PixelRect area, const char* capacity = nullptr) const
    {
        if (!paint.canvas || !menu.battery_) {
            return;
        }
        const auto battery = *menu.battery_;
        const bool low = !battery.charging && battery.percent <= 20;
        const auto color = low ? paint.theme.slots[COLOR_SLOT_CORAL] : paint.theme.hud_text;
        const auto fill_color = low ? color : accent();
        char text[8];
        std::snprintf(text, sizeof(text), "%s%u%%", battery.estimated ? "~" : "",
                      static_cast<unsigned>(battery.percent));
        auto label = paint;
        constexpr int icon_space = 30;
        const int gap = box.round ? 12 : 18;
        char stats[48]{};
        bool stacked = false;
        if (capacity) {
            const auto points = static_cast<unsigned long>(ecosystem.points());
            const auto fits = [&] {
                return Canvas::measure(stats, label.font).x + gap + icon_space +
                       Canvas::measure(text, label.font).x <= area.w;
            };
            std::snprintf(stats, sizeof(stats), box.round ? "◆ %lu %s" : "◆ %lu · %s", points, capacity);
            if (!fits()) {
                std::snprintf(stats, sizeof(stats), "◆%lu %s", points, capacity);
            }
            // The round display has room for a single line inside the sonar ring.
            if (!fits()) {
                if (box.round) {
                    label.font = FontFace::UiCompact;
                } else {
                    std::snprintf(stats, sizeof(stats), "◆ %lu", points);
                    stacked = true;
                }
            }
        }
        const int width = Canvas::measure(text, label.font).x;
        const int stats_width = Canvas::measure(stats, label.font).x;
        const int stats_space = capacity ? stats_width + gap : 0;
        const int left = center_x(area) - (stats_space + icon_space + width) / 2;
        if (stacked) {
            const int half = area.h / 2;
            label.label({left, area.y + 2, stats_width, half}, stats, gold());
            label.label({left, area.y + half - 2, stats_width, half}, capacity, gold());
        } else if (capacity) {
            label.label_left({left, area.y, stats_width, area.h}, stats, gold());
        }
        const int x = left + stats_space;
        const int y = center_y(area) - 7;
        auto& canvas = *paint.canvas;
        canvas.round_outline({x, y, 22, 14}, 2, color);
        canvas.rect({x + 22, y + 4, 2, 6}, color);
        if (battery.charging) {
            // The charging symbol replaces the fill to remain legible at every level.
            for (int offset = -1; offset <= 1; ++offset) {
                canvas.line({x + 13 + offset, y + 2}, {x + 8 + offset, y + 7}, fill_color);
                canvas.line({x + 13 + offset, y + 6}, {x + 8 + offset, y + 11}, fill_color);
            }
            canvas.rect({x + 8, y + 6, 6, 2}, fill_color);
        } else if (battery.percent) {
            const int fill = std::max(1, (battery.percent * 16 + 50) / 100);
            canvas.rect({x + 3, y + 3, fill, 8}, fill_color);
        }
        label.label({x + icon_space, area.y, width, area.h}, text, color);
    }

    void language_button(PixelRect area)
    {
        button(box.at(area), "中 / EN", Action::OpenPage, static_cast<unsigned>(Page::LanguagePicker));
    }

    void language_picker()
    {
        const int w = box.scale.w;
        const int h = box.scale.h;
        const int gap = box.compact_square ? 8 : 16;
        const int width = std::min((w - 3 * gap) / 2, box.round ? 160 : 196);
        const int height = box.wide ? 68 : box.compact_square ? 72 : 96;
        const int y = (h - height) / 2 + (box.wide ? 18 : 26);
        const auto title = menu.language_setup_ ? "选择语言 / Choose a language" : "语言 / Language";
        paint.label({0, y - 52, w, 44}, title, accent());
        button({(w - gap) / 2 - width, y, width, height}, "简体中文", Action::ChooseLanguage, 0, 0,
               !menu.language_setup_ && settings.language == Language::Chinese);
        button({(w + gap) / 2, y, width, height}, "English", Action::ChooseLanguage, 1, 0,
               !menu.language_setup_ && settings.language == Language::English);
    }

    void zone_actions(PixelRect cancel, PixelRect apply)
    {
        button(cancel, tr("取消", "Cancel"), Action::CancelZone);
        button(apply, tr("确认", "Apply"), Action::ApplyZone, 0, 0, true);
    }

    void header()
    {
        const auto& layout = box.geometry().header;
        const bool sub = menu.page_ != Page::Root;
#ifndef ESP_PLATFORM
        landmark("menu.header", box.at(layout.band));
#endif
        const auto title = menu.page_ == Page::Archive ? tr("生命档案", "Profile")
                         : menu.page_ == Page::Clock ? tr("时钟设定", "Clock settings") : tr("棱镜校准", "Prism setup");
        char capacity[16];
        char telemetry[48];
        ecosystem.format_fish_capacity(capacity, sizeof(capacity));
        std::snprintf(telemetry, sizeof(telemetry), box.wide ? tr("◆ %lu · 缸容 %s", "◆ %lu · Tank %s") : "◆ %lu · %s",
                      static_cast<unsigned long>(ecosystem.points()), capacity);
        if (box.round) {
            if (menu.tab_ == Tab::Biology && !sub) {
                std::array<ArcState, SPECIES_COUNT> arcs{};
                for (unsigned i = 0; i < arcs.size(); ++i) {
                    const auto id = static_cast<SpeciesId>(i);
                    arcs[i] = i == menu.species_ ? ArcState::Selected
                              : count_species(ecosystem, id) ? ArcState::Present
                              : ecosystem.unlocked(id) ? ArcState::Unlocked : ArcState::Locked;
                }
                paint.radial_arc_ring({box.scale.w / 2, box.scale.h / 2}, box.drawer().w / 2, arcs);
            } else {
                paint.radial_arc_ring({box.scale.w / 2, box.scale.h / 2}, box.drawer().w / 2);
            }
            if (!sub && menu.tab_ == Tab::System) {
                language_button(menu.battery_ ? PixelRect{135, 22, 98, 42} : PixelRect{176, 16, 114, 48});
                if (menu.battery_) {
                    battery_readout(box.at({238, 24, 88, 38}));
                }
            } else if (!sub && menu.battery_) {
                battery_readout(box.at(layout.telemetry), capacity);
            } else {
                paint.label(box.at(layout.title), sub ? title : telemetry, sub ? accent() : gold());
            }
            if (!sub && menu.tab_ == Tab::System) {
                const auto network_button = box.at(layout.system_network);
                const bool down = bind(network_button, 27, Action::OpenNetwork, 0, 0, tr("网络 ›", "Wi-Fi ›"));
                paint.box(network_button, false, down, 27);
                paint.signal(box.at(layout.network_signal), network.online() ? signal_bars(network.rssi()) : 0);
                auto label = paint;
                label.font = FontFace::UiCompact;
                label.label_left(box.at(layout.network_title), tr("网络 ›", "Wi-Fi ›"), ink(down, paint.theme.hud_text));
                char caption[60];
                const auto status = network.status();
                if (status == NetworkClockStatus::Connecting) {
                    std::snprintf(caption, sizeof(caption), tr("%s · 连接中", "%s · Joining"), network.ssid());
                } else if (network.has_saved_network()) {
                    std::snprintf(caption, sizeof(caption), "%s%s", network.saved_ssid(), network.online() ? "" : tr(" · 连不上", " · Failed"));
                } else {
                    std::snprintf(caption, sizeof(caption), "%s", tr("未配置 · 去连接", "Tap to set up"));
                }
                label.label_left(box.at(layout.network_caption), fitting_prefix(caption, 143, label.font),
                                 ink(down, network.online() ? accent() : muted()));
                button(box.at(layout.system_close), "×", Action::Close, 0, 0, false, false, 27);
            } else if (menu.pending_offset_) {
                const auto nav = box.at(layout.navigation);
                const int width = (nav.w - 6) / 2;
                zone_actions({nav.x, nav.y, width, nav.h}, {nav.x + nav.w - width, nav.y, width, nav.h});
            } else {
                button(box.at(layout.navigation), sub ? tr("‹ 返回", "‹ Back") : tr("× 关闭", "× Close"), sub ? Action::Back : Action::Close,
                       0, 0, sub, false, 32);
            }
        } else {
            if (sub) {
                if (menu.pending_offset_) {
                    zone_actions(box.at(layout.back), box.at(layout.close));
                } else {
                    button(box.at(layout.back), tr("‹ 返回", "‹ Back"), Action::Back);
                }
                if (box.wide) {
                    paint.label_left(box.at(layout.title), title, accent());
                } else {
                    paint.label(box.at(layout.title), title, accent());
                }
            }
            if (!menu.pending_offset_) {
                button(box.at(layout.close), "×", Action::Close, 0, 0, false, false, 0, true);
            }
            if (box.wide) {
                if (!sub && menu.tab_ == Tab::System) {
                    language_button(layout.short_telemetry);
                    if (menu.features_.sonar) {
                        led(box.at(layout.sonar), Sonar, settings.sonar_visible, tr("声呐环", "Sonar"), 6, true);
                    } else if (menu.battery_) {
                        battery_readout(box.at(layout.sonar));
                    }
                } else if (menu.battery_) {
                    battery_readout(box.at(layout.telemetry), capacity);
                } else {
                    paint.label(box.at(layout.telemetry), telemetry, gold());
                }
            }
        }
        if (sub) {
            return;
        }
        const bool square_battery_visible = !box.round && !box.wide && menu.battery_;
        if (square_battery_visible) {
            battery_readout(box.at(square_battery));
        }
        const auto& tabs = square_battery_visible ? square_battery_tabs : layout.tabs;
        for (unsigned i = 0; i < tab_labels.size(); ++i) {
            const auto area = box.at(tabs[i]);
            const bool active = i == static_cast<unsigned>(menu.tab_);
            button(area, tr(tab_labels[i], tabs_en[i]), Action::Tab, i, 0, active, false, box.round ? 22 : box.radius());
            if (paint.canvas && active && !box.round && !hits(area, paint.pressed)) {
                const int h = box.wide ? 3 : 4;
                paint.canvas->round_rect({area.x + 14, area.y + area.h - h - 1, area.w - 28, h}, h / 2, accent());
            }
        }
    }

    void notice()
    {
        if (!paint.canvas || !menu.notice_ || ecosystem.elapsed() >= menu.notice_until_) {
            return;
        }
        const auto area = box.at(box.geometry().header.notice);
        const int radius = box.round ? 24 : box.radius();
        paint.canvas->round_rect(area, radius, mix565(paint.theme.menu_bg, gold(), 54));
        paint.canvas->round_outline(area, radius, gold());
        const std::string_view message = menu.notice_;
        if (box.round && message == prism_exit_hint && settings.language == Language::Chinese) {
            const auto split = message.rfind(' ');
            const int line = Canvas::line_height(paint.font);
            paint.label({area.x, area.y + 1, area.w, line}, message.substr(0, split), gold());
            paint.label({area.x, area.y + 1 + line, area.w, line}, message.substr(split + 1), gold());
        } else if (box.round && Canvas::measure(message, paint.font).x > area.w - 20) {
            draw_wrapped(settings.language, paint, inset(area, 38, 1), message, gold());
        } else {
            paint.label(area, message, gold());
        }
    }

    void release_button(PixelRect area, SpeciesId species, unsigned count)
    {
        const auto* fish = menu.release_pending_ == species && ecosystem.elapsed() < menu.release_until_
                         ? ecosystem.newest_fish(species) : nullptr;
        if (!fish || fish->age_seconds < seconds_per_day) {
            button(area, tr("放生", "Release"), Action::RemoveFish, species, 0, false, count == 0);
            return;
        }
        const int radius = box.radius();
        const bool down = bind(area, radius, Action::RemoveFish, species, 0, tr("确认放生", "Confirm"));
        if (!paint.canvas) {
            return;
        }
        paint.canvas->round_rect(area, radius, mix565(paint.theme.menu_bg, gold(), down ? 100 : 54));
        paint.canvas->round_outline(area, radius, gold());
        if (box.wide) {
            paint.label(area, tr("确认", "Confirm"), gold());
            return;
        }
        char age[32];
        const auto days = static_cast<unsigned long>(fish->age_seconds / seconds_per_day);
        if (box.round) {
            std::snprintf(age, sizeof(age), tr("%lu 天", "%lud"), days);
        } else {
            std::snprintf(age, sizeof(age), tr("%s · %lu 天", "%s · %lud"), tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]), days);
        }
        const int line = Canvas::line_height(paint.font);
        if (Canvas::measure(age, paint.font).x <= area.w - 8) {
            const int top = center_y(area) - line;
            paint.label({area.x, top, area.w, line}, tr("再点放生", "Tap again"), gold());
            paint.label({area.x, top + line, area.w, line}, age, gold());
        } else {
            const int step = line + 3;
            const int top = center_y(area) - line / 2 - step;
            std::snprintf(age, sizeof(age), tr("%lu 天", "%lud"), days);
            paint.label({area.x, top, area.w, line}, tr("再点放生", "Tap again"), gold());
            paint.label({area.x, top + step, area.w, line}, tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]), gold());
            paint.label({area.x, top + 2 * step, area.w, line}, age, gold());
        }
    }

    void stepper(const SpeciesDef& species, unsigned count, bool unlocked)
    {
        const auto& layout = box.geometry().biology;
        const bool hidden = species.is_hidden_egg && !unlocked;
        const auto whole = box.at(layout.actions);
        if (hidden) {
#ifndef ESP_PLATFORM
            const ControlShape shape{whole, box.wide ? 0 : box.radius()};
            inspect(shape, shape, Action::Unlock, species.id, 0, tr("达成条件自动解锁", "Unlocks as you play"), false);
            if (box.wide) {
                landmark("biology.lore", whole, tr(species.lore_hint, species.lore_en));
            }
#endif
            if (box.wide) {
                draw_wrapped(settings.language, paint, whole, tr(species.lore_hint, species.lore_en), gold(), false);
            } else if (paint.canvas) {
                paint.canvas->round_rect(whole, box.radius(), mix565(paint.theme.menu_card_bg, gold(), 28));
                paint.canvas->round_outline(whole, box.radius(), mix565(paint.theme.hud_muted, gold(), 153));
                paint.label(whole, tr("主画面达成条件自动解锁", "Unlocks as you play"), gold());
            }
            return;
        }
        char value[64];
        if (!unlocked) {
            const bool afford = ecosystem.points() >= species.unlock_cost;
            if (afford && !box.wide && !box.round) {
                std::snprintf(value, sizeof(value), tr("解锁 %s · %u ◆", "Unlock %s · %u ◆"), tr(species.name_cn, species.name_en), species.unlock_cost);
            } else if (afford) {
                std::snprintf(value, sizeof(value), tr("解锁 · %u ◆", "Unlock · %u ◆"), species.unlock_cost);
            } else {
                std::snprintf(value, sizeof(value), tr("还差 %lu ◆", "Need %lu more ◆"),
                              static_cast<unsigned long>(species.unlock_cost - ecosystem.points()));
            }
            button(whole, value, Action::Unlock, species.id, 0, afford, !afford);
            return;
        }
        const auto release = box.at(layout.release);
        const auto plus = box.at(layout.add);
        const auto count_area = box.at(layout.count);
        const auto capacity = ecosystem.fish_capacity_for(species.id);
        const bool full = capacity == FishCapacity::CountLimit;
        const unsigned cost = species.is_hidden_egg ? species.unlock_cost : 0;
        release_button(release, species.id, count);
        button(plus, "+", Action::AddFish, species.id, 0, false,
               capacity != FishCapacity::Available || ecosystem.points() < cost, 0, true);
        if (!box.wide) {
            panel(count_area);
        }
        std::snprintf(value, sizeof(value), "%u", count);
        const bool caption = cost || full || (!box.round && !box.wide);
        const int line = Canvas::line_height(paint.font);
        auto figure = count_area;
        if (caption) {
            figure.h -= line;
        }
        number(figure, value, full ? gold() : accent());
        if (caption) {
            std::snprintf(value, sizeof(value), "%u ◆", cost);
            paint.label({count_area.x, figure.y + figure.h - 6, count_area.w, line},
                        cost ? value : full ? tr("已满", "Full") : tr("缸内数", "In tank"), full || cost ? gold() : muted());
        }
    }

    void biology()
    {
        const auto& layout = box.geometry().biology;
        const auto& species = TT_SPECIES[menu.species_];
        const unsigned count = count_species(ecosystem, species.id);
        const bool unlocked = ecosystem.unlocked(species.id);
        const bool hidden = species.is_hidden_egg && !unlocked;
        char index[24];
        std::snprintf(index, sizeof(index), "%02u/%u", menu.species_ + 1, static_cast<unsigned>(SPECIES_COUNT));
        const auto name = hidden ? tr("未知彩蛋", "Mystery") : tr(species.name_cn, species.name_en);
        if (box.wide) {
            panel(box.at(layout.card), 7);
            const auto area = box.at(layout.detail);
            const auto action_label = unlocked ? tr("档案 ›", "Profile ›") : tr("线索 ›", "Hint ›");
            const bool down = bind(area, 6, Action::Detail, 0, 0, action_label);
            if (down) {
                paint.box(area, false, true, 6);
            }
            paint.reticle_corners(box.at(layout.reticle), 7, ink(down, accent()));
            const auto sprite = box.at(layout.specimen);
#ifndef ESP_PLATFORM
            landmark("biology.specimen_art", sprite);
            landmark("biology.name", box.at(layout.name), name);
            landmark("biology.index", box.at(layout.caption), index);
#endif
            specimen(species, sprite, unlocked, down);
            paint.label(box.at(layout.detail_link), action_label, ink(down, accent()));
            paint.label_left(box.at(layout.name), name, hidden ? gold() : paint.theme.hud_text);
            paint.label_right(box.at(layout.caption), index, muted());
            filmstrip();
        } else {
            if (!box.round) {
                char points[24];
                char capacity[16];
                char readout[24];
                std::snprintf(points, sizeof(points), "◆ %lu", static_cast<unsigned long>(ecosystem.points()));
                ecosystem.format_fish_capacity(capacity, sizeof(capacity));
                std::snprintf(readout, sizeof(readout), tr("缸容 %s", "Tank %s"), capacity);
                const bool full = ecosystem.fish_capacity_for(SPECIES_SILVERFISH) != FishCapacity::Available;
                paint.label_left(box.at(layout.points), points, gold());
                paint.label_right(box.at(layout.capacity), readout, full ? gold() : paint.theme.hud_text);
                paint.box(box.at(layout.card), count != 0, false, 10);
                paint.reticle_corners(box.at(layout.reticle), 10, mix565(paint.theme.hud_muted, accent(), 160));
            }
            const int wing_radius = box.round ? 32 : 8;
            for (const int dir : {-1, 1}) {
                const auto wing = box.at(layout.wings[dir > 0]);
                if (box.round) {
                    button(wing, dir < 0 ? "‹" : "›", Action::Species, 0, dir, false, false, wing_radius, true);
                } else {
                    const ControlShape draw{inset(wing, 3, 3), wing_radius};
                    const bool down = bind(draw, {wing, wing_radius}, Action::Species, 0, dir, dir < 0 ? "‹" : "›");
                    if (down) {
                        paint.box(draw.area, false, true, draw.radius);
                    }
                    number(wing, dir < 0 ? "‹" : "›", ink(down, muted()));
                }
            }
            const auto area = box.at(layout.detail);
            const ControlShape draw{box.round ? area : inset(area, 0, 4), box.radius()};
            const bool down = bind(draw, {area, box.round ? 16 : 0}, Action::Detail, 0, 0,
                                   unlocked ? tr("档案 ›", "Profile ›") : tr("线索 ›", "Hint ›"));
            if (box.round || down) {
                paint.box(draw.area, count != 0, down, draw.radius);
            }
            if (box.round) {
                paint.reticle_corners(box.at(layout.reticle), 7, ink(down, accent()));
            }
            const auto name_area = box.at(layout.name);
#ifndef ESP_PLATFORM
            landmark("biology.name", name_area, name);
#endif
            paint.label(name_area, name, ink(down, hidden ? gold() : paint.theme.hud_text));
            if (hidden) {
                const auto lore_area = box.at(layout.hidden_lore);
#ifndef ESP_PLATFORM
                landmark("biology.lore", lore_area, tr(species.lore_hint, species.lore_en));
#endif
                draw_wrapped(settings.language, paint, lore_area, tr(species.lore_hint, species.lore_en), ink(down, gold()));
            } else {
                const auto sprite = box.at(box.round || unlocked ? layout.specimen : layout.locked_specimen);
#ifndef ESP_PLATFORM
                landmark("biology.specimen_art", sprite);
#endif
                specimen(species, sprite, unlocked, down);
                if (!unlocked && !box.round) {
                    const auto lore_area = box.at(layout.locked_lore);
#ifndef ESP_PLATFORM
                    landmark("biology.lore", lore_area, tr(species.lore_hint, species.lore_en));
#endif
                    draw_wrapped(settings.language, paint, lore_area, tr(species.lore_hint, species.lore_en), ink(down, muted()));
                }
            }
            if (!box.round || !hidden) {
                char caption[64];
                std::snprintf(caption, sizeof(caption), "%s · %s", index,
                              unlocked ? (box.round ? tr("档案 ›", "Profile ›") : tr("点击看档案 ›", "View profile ›")) : tr("线索 ›", "Hint ›"));
                const auto caption_area = box.at(layout.caption);
#ifndef ESP_PLATFORM
                landmark("biology.index", caption_area, index);
#endif
                paint.label(caption_area, caption, ink(down, hidden ? gold() : accent()));
            }
        }
        stepper(species, count, unlocked);
    }

    void filmstrip()
    {
        const auto& layout = box.geometry().filmstrip;
        const unsigned group = menu.species_ / strip_slots;
        for (unsigned i = 0; i < strip_slots && group * strip_slots + i < SPECIES_COUNT; ++i) {
            const unsigned index = group * strip_slots + i;
            const auto& species = TT_SPECIES[index];
            const bool unlocked = ecosystem.unlocked(species.id);
            const bool active = index == menu.species_;
            const auto area = box.at(layout.slots[i]);
            const auto label = species.is_hidden_egg && !unlocked ? tr("彩蛋", "Secret") : tr(species_short[index], short_names_en[index]);
            const bool down = bind(area, 6, Action::Species, index, 0, label);
            paint.box(area, active, down, 6);
            specimen(species, box.at(layout.art[i]), unlocked, down, false);
            paint.label(box.at(layout.names[i]), label,
                        ink(down, active ? accent() : unlocked ? paint.theme.hud_text : muted()));
            const auto count = count_species(ecosystem, species.id);
            if (paint.canvas && count > 0) {
                char value[16];
                std::snprintf(value, sizeof(value), "%u", count);
                const auto badge = box.at(layout.badges[i]);
                paint.canvas->round_rect(badge, 4, down ? paint.theme.menu_bg : accent());
                paint.label(badge, value, down ? accent() : paint.theme.menu_bg);
            }
        }
        const auto rail = box.at(layout.rail);
        const bool down = bind(rail, 6, Action::Group, 0, 0, "›");
        paint.box(rail, false, down, 6);
        paint.label(box.at(layout.rail_arrow), "›", ink(down, paint.theme.hud_text));
        char value[16];
        std::snprintf(value, sizeof(value), "%u/%u", group + 1, strip_groups);
        paint.label(box.at(layout.page_index), value, ink(down, accent()));
    }


    void archive()
    {
        const auto& layout = box.geometry().archive;
        const auto& species = TT_SPECIES[menu.species_];
        const bool unlocked = ecosystem.unlocked(species.id);
        const bool hidden = species.is_hidden_egg && !unlocked;
        const auto count = count_species(ecosystem, species.id);
        const auto* fish = fish_at(ecosystem, species.id, menu.archive_index_);
        const auto name = hidden ? tr("未知信号", "Mystery") : tr(species.name_cn, species.name_en);
        const auto empty = hidden ? tr("达成生态条件自动解锁", "Unlocks as you play") : unlocked ? tr("缸内当前无此物种", "None in your tank") : tr("物种尚未解锁", "Still locked");
        if (box.wide) {
            panel(box.at(layout.main_card), 7);
            panel(box.at(layout.empty_card), 7);
            specimen(species, box.at(layout.specimen), unlocked, false, false);
            draw_wrapped(settings.language, paint, box.at(layout.lore), tr(species.lore_hint, species.lore_en), hidden ? gold() : paint.theme.hud_text, false);
            if (!fish) {
                paint.label(box.at(layout.title), name, hidden ? gold() : accent());
                paint.label(box.at(layout.empty_label), empty, muted());
            }
        } else if (box.round) {
            panel(box.at(layout.main_card), 18);
            paint.label(box.at(layout.title), name, hidden ? gold() : accent());
            specimen(species, box.at(layout.specimen), unlocked, false);
            if (!fish) {
                draw_wrapped(settings.language, paint, box.at(layout.lore), tr(species.lore_hint, species.lore_en), hidden ? gold() : paint.theme.hud_text);
                paint.label(box.at(layout.empty_label), empty, muted());
            }
        } else {
            panel(box.at(layout.main_card), 10);
            specimen(species, box.at(layout.specimen), unlocked, false);
            paint.label_left(box.at(layout.title), name, hidden ? gold() : accent());
            draw_wrapped(settings.language, paint, box.at(layout.lore), tr(species.lore_hint, species.lore_en),
                         hidden ? gold() : paint.theme.hud_text, false);
            if (!fish) {
                panel(box.at(layout.empty_card), 10);
                paint.label(box.at(layout.empty_label), empty, muted());
            }
        }

        if (!fish) {
            return;
        }
        const std::array stages{tr("幼体", "Young"), tr("成体", "Adult"), tr("霓虹进化体", "Neon")};
        char personality[64];
        char age[64];
        char feed[48];
        char birth[24]{};
        std::snprintf(personality, sizeof(personality), "%s · %s", tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]),
                      stages[fish->stage()]);
        const auto minutes = static_cast<unsigned long>(fish->age_seconds / 60);
        std::tm date{};
        const auto ts = static_cast<std::time_t>(fish->birth_unix_seconds) + settings.utc_offset_minutes * 60;
        if (fish->birth_unix_seconds != 0 && gmtime_r(&ts, &date)) {
            std::strftime(birth, sizeof(birth), "%m-%d", &date);
        }
        if (birth[0]) {
            std::snprintf(age, sizeof(age), tr("%lu天%lu时%lu分 · %s", "%lud %luh %lum · %s"), minutes / 1440, minutes / 60 % 24,
                          minutes % 60, birth);
        } else {
            std::snprintf(age, sizeof(age), tr("%lu天%lu时%lu分", "%lud %luh %lum"), minutes / 1440, minutes / 60 % 24, minutes % 60);
        }
        std::snprintf(feed, sizeof(feed), tr("%lu 次", "%lu"), static_cast<unsigned long>(fish->feed_count));
        const std::array readouts{personality, age, feed};
        const std::array labels{tr("性格", "Trait"), tr("陪伴", "Age"), tr("抢食", "Meals")};
        const std::array colors{accent(), paint.theme.hud_text, gold()};
        for (unsigned i = 0; i < readouts.size(); ++i) {
            if (box.wide) {
                if (i == 0) {
                    paint.label_left(box.at(layout.profile_head), personality, colors[i]);
                    paint.label_right(box.at(layout.profile_name), name, muted());
                } else {
                    char line[80];
                    std::snprintf(line, sizeof(line), "%s %s", labels[i], readouts[i]);
                    paint.label_left(box.at(layout.readouts[i]), line, colors[i]);
                }
            } else if (box.round) {
                char line[80];
                std::snprintf(line, sizeof(line), "%s%s%s", i == 0 ? "" : labels[i], i == 0 ? "" : " ", readouts[i]);
                paint.label(box.at(layout.readouts[i]), line, colors[i]);
            } else {
                const auto row = box.at(count > 1 ? layout.short_readouts[i] : layout.readouts[i]);
                panel(row);
                paint.label_left(inset(row, 16, 0), labels[i], muted());
                paint.label_right(inset(row, 16, 0), readouts[i], colors[i]);
            }
        }
        if (count > 1) {
            const auto previous = box.at(layout.previous);
            const auto next = box.at(layout.next);
            button(previous, box.wide || box.round ? "‹" : tr("‹ 上条", "‹ Prev"), Action::Archive, 0, -1,
                   false, false, box.round ? 30 : box.radius(), box.round);
            button(next, box.wide || box.round ? "›" : tr("下条 ›", "Next ›"), Action::Archive, 0, 1,
                   false, false, box.round ? 30 : box.radius(), box.round);
            char value[16];
            std::snprintf(value, sizeof(value), "%u/%u", menu.archive_index_ + 1, count);
            const auto index_area = box.at(layout.index);
#ifndef ESP_PLATFORM
            landmark("archive.page_index", index_area, value);
#endif
            paint.label(index_area, value, accent());
        }
    }

    void scape()
    {
        const auto& layout = box.geometry().scape;
        const auto count = static_cast<unsigned>(ecosystem.weeds().size());
        const auto capacity = static_cast<unsigned>(ecosystem.weed_capacity());
        const int percent = std::clamp(static_cast<int>(std::lround(ecosystem.weed_density() * 100)), 0, 100);
        char value[48];
        std::snprintf(value, sizeof(value), tr("%d%% · %u/%u株", "%d%% · %u/%u"), percent, count, capacity);
        if (box.round) {
            auto title = paint;
            if (settings.language == Language::English) {
                title.font = FontFace::UiCompact;
            }
            title.label_left(box.at(layout.weed_label), tr("水草", "Plants"), paint.theme.hud_text);
            paint.seaweed_meter(box.at(layout.weed_meter), percent);
            paint.label_right(box.at(layout.weed_count), value, paint.theme.seaweed_tip);
        } else {
            panel(box.at(layout.panel), box.wide ? 7 : 10);
            paint.label_left(box.at(layout.weed_label), tr("水草", "Plants"), paint.theme.hud_text);
            paint.label_right(box.at(layout.weed_count),
                              value, paint.theme.seaweed_tip);
            paint.seaweed_meter(box.at(layout.weed_meter), percent);
        }

        const std::array labels{tr("减株", "Remove"), tr("增株", "Add"), tr("修剪", "Trim")};
        constexpr std::array actions{Action::RemoveWeed, Action::AddWeed, Action::TrimWeeds};
        for (unsigned i = 0; i < labels.size(); ++i) {
            const auto area = box.at(layout.actions[i]);
            button(area, labels[i], actions[i], 0, 0, false, i == 1 ? count >= capacity : count == 0,
                   box.round ? 12 : box.radius());
        }
        for (unsigned i = 0; i < THEME_COUNT; ++i) {
            const auto area = box.at(layout.themes[i]);
            const auto& theme = TT_THEMES[i];
            const int radius = box.round ? 12 : compact() ? 6 : 10;
            const bool down = bind(area, radius, Action::Theme, i, 0, tr(theme.name_cn, themes_en[i]));
            const bool active = settings.theme == i;
            paint.box(area, active, down, radius);
            const int dx = box.round || box.wide ? 8 : 12;
            const int dw = box.round ? 32 : box.wide ? 30 : 44;
            const int dy = box.round ? 9 : box.wide ? 8 : 12;
            paint.theme_swatch({area.x + dx, area.y + dy, dw, area.h - 2 * dy}, theme);
            const int label_x = box.round || box.wide ? 48 : 68;
            paint.label_left({area.x + label_x, area.y, area.w - label_x, area.h}, tr(theme.name_cn, themes_en[i]),
                             ink(down, active ? accent() : paint.theme.hud_text));
            if (paint.canvas && active && !down) {
                const int dot = box.wide ? 6 : 8;
                paint.canvas->round_rect({area.x + area.w - dot - 9, area.y + 9, dot, dot}, dot / 2, accent());
            }
        }
    }

    void system()
    {
        const auto& layout = box.geometry().system;
        char clock[32];
        char prism[32];
        char brightness[24];
        const auto level = std::min<unsigned>(settings.brightness_level, kAutomaticBrightnessLevel);
        const auto percent = brightness_for(settings, menu.features_, local_minutes);
        if (box.round) {
            format_clock(clock, sizeof(clock), local_minutes);
            std::snprintf(prism, sizeof(prism), "%u%%", settings.prism_viewport_scale);
            std::snprintf(brightness, sizeof(brightness), "%s %u%%", tr(brightness_labels[level], brightness_en[level]), percent);
            const std::array titles{tr("时钟", "Clock"), tr("棱镜", "Prism"), tr("声呐环", "Sonar"), tr("亮度", "Brightness")};
            const std::array<const char*, 4> states{clock, prism, settings.sonar_visible ? "ON" : "OFF", brightness};
            const std::array on{settings.clock_enabled, settings.prism_enabled, settings.sonar_visible, false};
            for (unsigned i = 0; i < titles.size(); ++i) {
                if ((i == 1 && !menu.features_.prism) || (i == 2 && !menu.features_.sonar) ||
                    (i == 3 && !menu.features_.brightness)) {
                    continue;
                }
                const auto area = box.at(layout.cards[i]);
                bool down;
                if (i < 2) {
                    const auto page = i == 0 ? Page::Clock : Page::Prism;
                    down = bind(area, 16, Action::OpenPage, static_cast<unsigned>(page), 0, titles[i]);
                } else if (i == 2) {
                    down = bind(area, 16, Action::Setting, Sonar, 0, titles[i]);
                } else {
                    down = bind(area, 16, Action::Setting, Brightness, cycle(level, brightness_labels.size(), 1),
                                titles[i]);
                }
                paint.box(area, on[i], down, 16);
                auto title = paint;
                if (i == 3 && settings.language == Language::English) {
                    title.font = FontFace::UiCompact;
                }
                title.label_left(box.at(layout.labels[i]), titles[i], ink(down, paint.theme.hud_text));
                paint.label_left(box.at(layout.values[i]), states[i],
                                 ink(down, i == 3 || on[i] ? accent() : muted()));
                if (i < 3) {
                    paint.led_strip(box.at(layout.leds[i]), on[i], down);
                    if (i < 2) {
                        paint.label_right(box.at(layout.values[i]), "›", ink(down, muted()));
                    }
                } else if (paint.canvas) {
                    const auto unlit = mix565(paint.theme.menu_bg, paint.theme.hud_muted, 76);
                    for (unsigned segment = 0; segment < 3; ++segment) {
                        const auto color = segment <= level ? ink(down, accent()) : unlit;
                        paint.canvas->round_rect(box.at(layout.segments[segment]), 2, color);
                    }
                }
            }
            return;
        }

        std::snprintf(brightness, sizeof(brightness), "%u%%", percent);
        if (box.wide) {
            format_clock(clock, sizeof(clock), local_minutes);
            std::snprintf(prism, sizeof(prism), "%u%%", settings.prism_viewport_scale);
            panel(box.at(layout.cards[0]), 7);
            paint.label_left(box.at(layout.labels[0]), tr("时钟", "Clock"), paint.theme.hud_text);
            paint.label_right(box.at(layout.values[0]), clock, accent());
            led(box.at(layout.enable[0]), Clock, settings.clock_enabled, settings.clock_enabled ? "ON" : "OFF", 6, true);
            button(box.at(layout.open[0]), tr("调时 ›", "Set ›"), Action::OpenPage, static_cast<unsigned>(Page::Clock));
            if (menu.features_.prism) {
                panel(box.at(layout.cards[1]), 7);
                paint.label_left(box.at(layout.labels[1]), tr("棱镜", "Prism"), paint.theme.hud_text);
                paint.label_right(box.at(layout.values[1]), prism, accent());
                led(box.at(layout.enable[1]), Prism, settings.prism_enabled, settings.prism_enabled ? "ON" : "OFF", 6, true);
                button(box.at(layout.open[1]), tr("校准 ›", "Adjust ›"), Action::OpenPage, static_cast<unsigned>(Page::Prism));
            }
            network_card(box.at(layout.network));
            if (menu.features_.brightness) {
                panel(box.at(layout.brightness_card), 7);
                paint.label_left(box.at(layout.brightness_label), tr("亮度", "Brightness"), paint.theme.hud_text);
                paint.label_right(box.at(layout.brightness_value), brightness, accent());
            }
        } else {
            char time[8];
            format_clock(time, sizeof(time), local_minutes);
            std::snprintf(clock, sizeof(clock), tr("%s · 调时 ›", "%s · Set time ›"), time);
            std::snprintf(prism, sizeof(prism), tr("%u%% · 校准 ›", "%u%% · Adjust ›"), settings.prism_viewport_scale);
            const unsigned row_count = menu.features_.prism ? 2 : 1;
            for (unsigned i = 0; i < row_count; ++i) {
                const auto area = box.at(layout.cards[i]);
                const auto label = i == 0 ? tr("桌面时钟", "Clock") : tr("棱镜投影", "Prism mode");
                const auto page = i == 0 ? Page::Clock : Page::Prism;
                const bool down = bind(area, 10, Action::OpenPage, static_cast<unsigned>(page), 0, label);
                paint.box(area, false, down, 10);
                paint.label_left(box.at(layout.labels[i]), label,
                                 ink(down, paint.theme.hud_text));
                paint.label_left(box.at(layout.values[i]), i == 0 ? clock : prism, ink(down, accent()));
                const bool on = i == 0 ? settings.clock_enabled : settings.prism_enabled;
                led(box.at(layout.enable[i]), i == 0 ? Clock : Prism, on, on ? "ON" : "OFF", 10);
            }
            auto network_area = layout.narrow_network;
            if (menu.features_.sonar) {
                network_area.w -= 104;
            }
            network_card(box.at(network_area));
            language_button(menu.features_.sonar ? PixelRect{218, 284, 96, 84} : layout.sonar);
            if (menu.features_.sonar) {
                led(box.at(layout.sonar), Sonar, settings.sonar_visible, tr("声呐环", "Sonar"), 10);
            }
            if (menu.features_.brightness) {
                panel(box.at(layout.brightness_card), 10);
                auto light = paint;
                if (settings.language == Language::English) {
                    light.font = FontFace::UiCompact;
                }
                light.label_left(box.at(layout.brightness_label), tr("亮度", "Brightness"), paint.theme.hud_text);
                paint.label_left(box.at(layout.brightness_value), brightness, accent());
            }
        }

        if (!menu.features_.brightness) {
            return;
        }
        for (unsigned i = 0; i < brightness_labels.size(); ++i) {
            const auto area = box.at(layout.brightness[i]);
            const auto text = tr(box.wide && i == 3 ? "自" : brightness_labels[i], brightness_en[i]);
            button(area, text, Action::Setting, Brightness, i, level == i);
        }
    }

    void network_card(PixelRect area)
    {
        const int pad = box.wide ? 9 : 20;
        const int radius = box.wide ? 7 : 10;
        const bool down = bind(area, radius, Action::OpenNetwork, 0, 0, tr("网络", "Wi-Fi"));
        auto small = paint;
        small.font = FontFace::UiCompact;
        paint.box(area, false, down, radius);
        const auto left = area.x + pad;
        const auto online = network.online();
        const auto status = network.status();
        const char* state = online ? tr("已连接", "Online") : status == NetworkClockStatus::Connecting ? tr("连接中", "Joining") :
                            network.has_saved_network() ? tr("连不上", "Failed") : tr("未连接", "Offline");
        char name[60];
        if (status == NetworkClockStatus::Connecting) {
            std::snprintf(name, sizeof(name), "%s", network.ssid());
        } else if (network.has_saved_network()) {
            std::snprintf(name, sizeof(name), "%s%s", network.saved_ssid(), box.wide ? "" : tr(" · 设置 ›", " · Edit ›"));
        } else {
            std::snprintf(name, sizeof(name), "%s", tr("未配置 · 去连接 ›", "Set up ›"));
        }
        const auto name_width = box.wide ? area.w - 2 * pad : area.w - 140;
        paint.label_left({left, area.y + 10, area.w - 2 * pad, 30}, tr("网络", "Wi-Fi"), ink(down, paint.theme.hud_text));
        small.label_left({left, area.y + 40, name_width, 27}, fitting_prefix(name, name_width, small.font),
                         ink(down, online ? accent() : muted()));
        const int signal_x = box.wide ? area.x + area.w - 38 : area.x + area.w - 128;
        const int signal_y = box.wide ? area.y + 15 : area.y + 32;
        paint.signal({signal_x, signal_y, 24, 18}, online ? signal_bars(network.rssi()) : 0);
        if (box.wide) {
            small.label({left, area.y + 66, area.w - 2 * pad, 36}, online ? tr("设置 ›", "Edit ›") : state,
                        ink(down, online ? accent() : muted()));
        } else {
            small.label_left({signal_x + 30, signal_y - 9, 78, 34}, state, ink(down, online ? accent() : muted()));
        }
    }

    void adjust(PixelRect area, SettingId setting, int direction, int radius = 0)
    {
        const auto label = setting == Viewport ? (direction < 0 ? "−5%" : "+5%") : (direction < 0 ? "−" : "+");
        button(area, label, Action::Setting, setting, direction, false, false, radius, setting != Viewport);
    }

    void time_digits(PixelRect area, bool split = false)
    {
#ifndef ESP_PLATFORM
        landmark("clock.digits", area);
#endif
        if (!paint.canvas) {
            return;
        }
        if (!local_minutes) {
            if (split) {
                number({area.x, area.y, 184, area.h}, "--", muted());
                number({area.x + area.w - 184, area.y, 184, area.h}, "--", muted());
                number(area, ":", muted());
            } else {
                number(area, "--:--", muted());
            }
            return;
        }
        auto digits = paint;
        digits.font = FontFace::ClockSmall;
        const auto color = settings.clock_enabled ? accent() : paint.theme.clock_color;
        const auto time = *local_minutes % minutes_per_day;
        char value[16];
        if (split) {
            std::snprintf(value, sizeof(value), "%02u", time / 60);
            digits.label({area.x, area.y, 184, area.h}, value, color);
            std::snprintf(value, sizeof(value), "%02u", time % 60);
            digits.label({area.x + area.w - 184, area.y, 184, area.h}, value, color);
            digits.label(area, ":", muted());
        } else {
            std::snprintf(value, sizeof(value), "%02u:%02u", time / 60, time % 60);
            digits.label(area, value, color);
        }
    }

    void time_sync(PixelRect area)
    {
        const bool online = network.online();
        const bool on = online && settings.ntp_enabled;
        const int radius = box.radius();
        const bool down = bind(area, radius, online ? Action::Setting : Action::OpenNetwork, TimeSync, 0, tr("校时", "Time sync"));
        paint.box(area, on, down, radius);
        auto small = paint;
        small.font = compact() ? FontFace::UiSmall : FontFace::UiCompact;
        const int line = Canvas::line_height(small.font);
        small.label({area.x, center_y(area) - line - 2, area.w, line}, tr("校时", "Time sync"), ink(down, paint.theme.hud_text));
        small.label({area.x, center_y(area) + 2, area.w, line},
                      online ? on ? "ON" : "OFF" : tr("未联网 ›", "Connect ›"), ink(down, on ? accent() : online ? muted() : gold()));
    }

    void utc_offset(PixelRect area, std::string_view text)
    {
#ifndef ESP_PLATFORM
        landmark("clock.utc_offset", area, text);
#endif
        paint.label(area, text, accent());
    }

    void clock()
    {
        const auto& layout = box.geometry().clock;
        char tz[24];
        format_time_zone(tz, sizeof(tz));
        const bool on = settings.clock_enabled;
        if (menu.features_.smart_night && layout.smart_night.w) {
            const auto area = box.at(layout.smart_night);
            const bool enabled = settings.smart_night;
            const auto label = !enabled ? "OFF" : local_minutes ? "ON" : tr("待校时", "Time not set");
            const bool down = bind(area, box.radius(), Action::Setting, SmartNight, 0, tr("夜间", "Auto-dim"));
            paint.box(area, enabled, down, box.radius());
            paint.label({area.x, area.y, area.w, area.h / 2}, tr("夜间", "Auto-dim"), ink(down, paint.theme.hud_text));
            auto state = paint;
            if (settings.language == Language::English && enabled && !local_minutes) {
                state.font = FontFace::UiCompact;
            }
            state.label({area.x, center_y(area), area.w, area.h / 2}, label,
                        ink(down, !enabled ? muted() : local_minutes ? accent() : gold()));
        }
        if (box.round) {
            led(box.at(layout.enabled), Clock, on, on ? tr("时钟 ON", "Clock ON") : tr("时钟 OFF", "Clock OFF"), 14, true);
            adjust(box.at(layout.hour_up), Hour, 1);
            adjust(box.at(layout.hour_down), Hour, -1);
            adjust(box.at(layout.minute_up), Minute, 1);
            adjust(box.at(layout.minute_down), Minute, -1);
            time_digits(box.at(layout.digits));
            utc_offset(box.at(layout.utc_offset), tz);
            adjust(box.at(layout.timezone_down), TimeZone, -1);
            adjust(box.at(layout.timezone_up), TimeZone, 1);
            time_sync(box.at(layout.sync));
        } else if (box.wide) {
            panel(box.at(layout.digits_panel), 7);
            adjust(box.at(layout.hour_up), Hour, 1);
            adjust(box.at(layout.hour_down), Hour, -1);
            adjust(box.at(layout.minute_up), Minute, 1);
            adjust(box.at(layout.minute_down), Minute, -1);
            time_digits(box.at(layout.digits));
            panel(box.at(layout.zone_panel), 7);
            utc_offset(box.at(layout.utc_offset), tz);
            adjust(box.at(layout.timezone_down), TimeZone, -1);
            adjust(box.at(layout.timezone_up), TimeZone, 1);
            led(box.at(layout.enabled), Clock, on, on ? tr("时钟 ON", "Clock ON") : tr("时钟 OFF", "Clock OFF"), 6, true);
            time_sync(box.at(layout.sync));
        } else {
            adjust(box.at(layout.hour_up), Hour, 1);
            adjust(box.at(layout.hour_down), Hour, -1);
            adjust(box.at(layout.minute_up), Minute, 1);
            adjust(box.at(layout.minute_down), Minute, -1);
            led(box.at(layout.enabled), Clock, on, on ? "ON" : "OFF", 8, true);
            time_sync(box.at(layout.sync));
            time_digits(box.at(layout.digits), true);
            panel(box.at(layout.zone_panel), 10);
            adjust(box.at(layout.timezone_down), TimeZone, -1);
            adjust(box.at(layout.timezone_up), TimeZone, 1);
            paint.label(box.at(layout.zone_title), tr("时区", "Time zone"), muted());
            utc_offset(box.at(layout.utc_offset), tz);
        }
    }

    void prism()
    {
        const auto& layout = box.geometry().prism;
        const auto horizontal = settings.prism_mirror_h;
        const auto vertical = settings.prism_mirror_v;
        const auto time = ecosystem.elapsed();
        char value[24];
        std::snprintf(value, sizeof(value), "%u%%", settings.prism_viewport_scale);
        if (box.round) {
            const bool on = settings.prism_enabled;
            led(box.at(layout.enabled), Prism, on, on ? tr("棱镜模式 ON", "Prism ON") : tr("棱镜模式 OFF", "Prism OFF"));
            led(box.at(layout.mirror_h), MirrorHorizontal, horizontal, horizontal ? tr("水平 ON", "Flip X ON") : tr("水平 OFF", "Flip X OFF"), 14, true);
            led(box.at(layout.mirror_v), MirrorVertical, vertical, vertical ? tr("垂直 ON", "Flip Y ON") : tr("垂直 OFF", "Flip Y OFF"), 14, true);
            panel(box.at(layout.panel));
            const auto preview = box.at(layout.preview);
#ifndef ESP_PLATFORM
            if (control_inspection_active()) {
                const int line = Canvas::line_height(paint.font);
                landmark("prism.viewport_label", {preview.x, preview.y + preview.h - line - 4, preview.w, line}, value);
            }
#endif
            paint.draw_prism_preview(preview, board(), settings, time);
            adjust(box.at(layout.viewport_down), Viewport, -1, 12);
            adjust(box.at(layout.viewport_up), Viewport, 1, 12);
        } else if (box.wide) {
            paint.draw_prism_preview(box.at(layout.preview), board(), settings, time);
            led(box.at(layout.mirror_h), MirrorHorizontal, horizontal, horizontal ? tr("水平镜像 ON", "Flip X ON") : tr("水平镜像 OFF", "Flip X OFF"), 6, true);
            led(box.at(layout.mirror_v), MirrorVertical, vertical, vertical ? tr("垂直镜像 ON", "Flip Y ON") : tr("垂直镜像 OFF", "Flip Y OFF"), 6, true);
            panel(box.at(layout.panel), 7);
            std::snprintf(value, sizeof(value), tr("视口 %u%%", "Scale %u%%"), settings.prism_viewport_scale);
            const auto viewport_label = box.at(layout.viewport_value);
#ifndef ESP_PLATFORM
            landmark("prism.viewport_label", viewport_label, value);
#endif
            paint.label(viewport_label, value, accent());
            adjust(box.at(layout.viewport_down), Viewport, -1);
            adjust(box.at(layout.viewport_up), Viewport, 1);
        } else {
            paint.draw_prism_preview(box.at(layout.preview), board(), settings, time);
            led(box.at(layout.mirror_h), MirrorHorizontal, horizontal, horizontal ? tr("水平 ON", "Flip X ON") : tr("水平 OFF", "Flip X OFF"));
            led(box.at(layout.mirror_v), MirrorVertical, vertical, vertical ? tr("垂直 ON", "Flip Y ON") : tr("垂直 OFF", "Flip Y OFF"));
            panel(box.at(layout.panel), 10);
            adjust(box.at(layout.viewport_down), Viewport, -1);
            adjust(box.at(layout.viewport_up), Viewport, 1);
            paint.label(box.at(layout.viewport_title), tr("视口缩放", "Scale"), muted());
            const auto viewport_label = box.at(layout.viewport_value);
#ifndef ESP_PLATFORM
            landmark("prism.viewport_label", viewport_label, value);
#endif
            number(viewport_label, value, accent());
        }
    }

    void compact_link(PixelRect area, std::string_view label, Page page)
    {
        button(box.at(area), label, Action::OpenPage, static_cast<unsigned>(page));
    }

    void compact_header(std::string_view title)
    {
        const auto title_area = box.at(layout::compact_square::title);
#ifndef ESP_PLATFORM
        landmark("menu.header", title_area, title);
#endif
        if (menu.pending_offset_) {
            zone_actions(box.at(layout::compact_square::back), box.at(layout::compact_square::close));
        } else {
            button(box.at(layout::compact_square::back), tr("‹ 返回", "‹ Back"), Action::Back);
            button(box.at(layout::compact_square::close), "×", Action::Close);
        }
        paint.label(title_area, title, accent());
    }

    void compact_home()
    {
        using namespace layout::compact_menu;
        const auto title = box.at(home_title);
#ifndef ESP_PLATFORM
        landmark("menu.header", title, tr("鱼缸菜单", "Menu"));
#endif
        if (menu.battery_) {
            const auto left = box.at(tiles[0]);
            const auto right = box.at(tiles[1]);
            paint.label({left.x, title.y, left.w, title.h}, tr("鱼缸菜单", "Menu"), accent());
            battery_readout({right.x, title.y, right.w, title.h});
        } else {
            paint.label(title, tr("鱼缸菜单", "Menu"), accent());
        }
        compact_link(tiles[0], tr("生物", "Tank"), Page::Biology);
        compact_link(tiles[1], tr("造景", "Decor"), Page::Scape);
        compact_link(tiles[2], tr("系统", "System"), Page::System);
        button(box.at(tiles[3]), tr("关闭", "Close"), Action::Close);
    }

    void compact_arrow(PixelRect area, PixelRect target, Action action, int direction)
    {
        const auto draw = box.at(area);
        const bool down = bind({draw, box.radius()}, {box.at(target), 0}, action, 0, direction,
                               direction < 0 ? "‹" : "›");
        paint.box(draw, false, down, box.radius());
        if (paint.canvas) {
            const int x = center_x(draw);
            const int y = center_y(draw);
            const auto color = ink(down, accent());
            for (int offset = -1; offset <= 1; ++offset) {
                const Pixels tip{x + direction * 4 + offset, y};
                paint.canvas->line({x - direction * 4 + offset, y - 8}, tip, color);
                paint.canvas->line(tip, {x - direction * 4 + offset, y + 8}, color);
            }
        }
    }

    void compact_biology()
    {
        using namespace layout::compact_menu;
        compact_header("");
        const auto header = box.at(layout::compact_square::title);
        char capacity[16];
        ecosystem.format_fish_capacity(capacity, sizeof(capacity));
        char label[48];
        std::snprintf(label, sizeof(label), "◆ %lu", static_cast<unsigned long>(ecosystem.points()));
        if (Canvas::measure(label, paint.font).x > header.w) {
            std::snprintf(label, sizeof(label), "%lu", static_cast<unsigned long>(ecosystem.points()));
        }
        paint.label({header.x, header.y + 6, header.w, 22}, label, gold());
        std::snprintf(label, sizeof(label), tr("缸容 %s", "Tank %s"), capacity);
        paint.label({header.x, header.y + 31, header.w, 22}, label, accent());
        const auto& species = TT_SPECIES[menu.species_];
        const bool unlocked = ecosystem.unlocked(species.id);
        const bool hidden = species.is_hidden_egg && !unlocked;
        const auto name = hidden ? tr("未知彩蛋", "Mystery") : tr(species.name_cn, species.name_en);
        const auto name_area = box.at(species_name);
        const auto card = box.at(layout::compact_menu::specimen);
        const auto* fish = ecosystem.newest_fish(species.id);
        const bool confirm = fish && fish->age_seconds >= kFishReleaseConfirmationAge &&
                             menu.release_pending_ == species.id && ecosystem.elapsed() < menu.release_until_;
        const auto caption = unlocked ? tr("档案", "Info") : tr("线索", "Hint");
        const bool down = bind(card, box.radius(), Action::Detail, 0, 0, caption);
        paint.box(card, false, down, box.radius());
#ifndef ESP_PLATFORM
        landmark("biology.name", name_area, name);
#endif
        paint.label(name_area, name, ink(down, hidden ? gold() : paint.theme.hud_text));
        if (confirm) {
            paint.label(box.at({66, 96, 108, 24}), tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]), ink(down, gold()));
            std::snprintf(label, sizeof(label), tr("陪伴 %lu 天", "Age %lud"),
                          static_cast<unsigned long>(fish->age_seconds / seconds_per_day));
            paint.label(box.at({66, 121, 108, 26}), label, ink(down, muted()));
        } else if (hidden) {
            const auto lore = box.at(species_lore);
#ifndef ESP_PLATFORM
            landmark("biology.lore", lore, tr(species.lore_hint, species.lore_en));
#endif
            draw_wrapped(settings.language, paint, lore, tr(species.lore_hint, species.lore_en), ink(down, gold()));
        } else {
            const auto art = box.at(species_art);
#ifndef ESP_PLATFORM
            landmark("biology.specimen_art", art);
#endif
            specimen(species, art, unlocked, down);
            std::snprintf(label, sizeof(label), "%02u/%02u %s ›", menu.species_ + 1u,
                          static_cast<unsigned>(SPECIES_COUNT), caption);
            paint.label(box.at(species_caption), label, ink(down, accent()));
        }
        compact_arrow(previous_species, previous_species_hit, Action::Species, -1);
        compact_arrow(next_species, next_species_hit, Action::Species, 1);

        const auto stock_area = box.at(layout::compact_menu::unlock);
        if (hidden) {
            const ControlShape shape{stock_area, box.radius()};
#ifndef ESP_PLATFORM
            inspect(shape, shape, Action::Unlock, species.id, 0, tr("自动解锁", "Unlocks as you play"), false);
#endif
            auto painter = paint;
            painter.pressed.reset();
            painter.button(shape.area, tr("自动解锁", "Unlocks as you play"), false, true, shape.radius);
            return;
        }
        if (!unlocked) {
            const bool afford = ecosystem.points() >= species.unlock_cost;
            if (afford) {
                std::snprintf(label, sizeof(label), tr("解锁 · %u ◆", "Unlock · %u ◆"), static_cast<unsigned>(species.unlock_cost));
            } else {
                std::snprintf(label, sizeof(label), tr("还差 %lu ◆", "Need %lu more ◆"),
                              static_cast<unsigned long>(species.unlock_cost - ecosystem.points()));
            }
            button(stock_area, label, Action::Unlock, species.id, 0, afford, !afford);
            return;
        }
        button(box.at(layout::compact_menu::release), confirm ? tr("确认放生", "Confirm") : tr("− 放生", "Release"), Action::RemoveFish,
               species.id, 0, confirm, !fish);
        const auto amount = box.at(layout::compact_menu::count);
        std::snprintf(label, sizeof(label), "%u", static_cast<unsigned>(count_species(ecosystem, species.id)));
        paint.label({amount.x, amount.y + 8, amount.w, 24}, label, accent());
        paint.label({amount.x, amount.y + 33, amount.w, 22}, tr("缸内数", "In tank"), muted());
        const auto status = ecosystem.fish_stock(species.id);
        const unsigned cost = Ecosystem::fish_stock_cost(species.id);
        const char* action = tr("+ 投放", "+ Add");
        if (status == FishStock::CountLimit) {
            std::snprintf(label, sizeof(label), tr("已满%u条", "Full (%u)"), static_cast<unsigned>(board().scene.max_fish_cap));
            action = label;
        } else if (status == FishStock::VolumeLimit) {
            action = tr("空间不足", "No room");
        } else if (cost) {
            if (status == FishStock::InsufficientPoints) {
                std::snprintf(label, sizeof(label), tr("差 %u ◆", "Need %u ◆"), cost - static_cast<unsigned>(ecosystem.points()));
            } else {
                std::snprintf(label, sizeof(label), "+ %u ◆", cost);
            }
            action = label;
        }
        button(box.at(stock), action, Action::AddFish, species.id, 0, false, status != FishStock::Available);
    }

    void compact_archive()
    {
        using namespace layout::compact_menu;
        compact_header(tr("生物档案", "Profile"));
        const auto& species = TT_SPECIES[menu.species_];
        const auto count = count_species(ecosystem, species.id);
        const auto* fish = fish_at(ecosystem, species.id, menu.archive_index_);
        const bool unlocked = ecosystem.unlocked(species.id);
        if (!fish) {
            panel(box.at(empty_archive_card));
            specimen(species, box.at(empty_archive_art), unlocked, false);
            const auto label = unlocked ? tr("暂未投放此物种", "None in your tank") :
                species.is_hidden_egg ? tr("达成条件自动解锁", "Unlocks as you play") : tr("物种尚未解锁", "Still locked");
            draw_wrapped(settings.language, paint, box.at(empty_archive_label), tr(species.lore_hint, species.lore_en), paint.theme.hud_text);
            paint.label(box.at({12, 193, 216, 24}), label, muted());
            return;
        }
        panel(box.at(archive_card));
        specimen(species, box.at(archive_art), unlocked, false);
        auto detail = box.at(archive_details);
        detail.h /= 4;
        const std::array stages{tr("幼体", "Young"), tr("成体", "Adult"), tr("霓虹进化体", "Neon")};
        paint.label_left(detail, tr(species.name_cn, species.name_en), accent());
        paint.label(box.at({10, 145, 79, 22}), stages[fish->stage()], gold());
        detail.y += detail.h;
        paint.label_left(detail, tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]), paint.theme.hud_text);
        detail.y += detail.h;
        char value[36];
        const auto minutes = static_cast<unsigned long>(fish->age_seconds / 60);
        if (minutes >= 1440) {
            std::snprintf(value, sizeof(value), tr("陪伴 %lu 天", "Age %lud"), minutes / 1440);
        } else if (minutes >= 60) {
            std::snprintf(value, sizeof(value), tr("陪伴 %lu 小时", "Age %luh"), minutes / 60);
        } else {
            std::snprintf(value, sizeof(value), tr("陪伴 %lu 分钟", "Age %lum"), minutes);
        }
        paint.label_left(detail, value, muted());
        detail.y += detail.h;
        std::snprintf(value, sizeof(value), tr("抢食 %lu 次", "Meals %lu"), static_cast<unsigned long>(fish->feed_count));
        if (Canvas::measure(value, paint.font).x > detail.w) {
            std::snprintf(value, sizeof(value), tr("抢食 %lu", "Ate %lu"), static_cast<unsigned long>(fish->feed_count));
        }
        paint.label_left(detail, value, muted());
        if (count > 1) {
            compact_arrow(archive_previous, archive_previous_hit, Action::Archive, -1);
            compact_arrow(archive_next, archive_next_hit, Action::Archive, 1);
            char index[20];
            std::snprintf(index, sizeof(index), "%u / %u", menu.archive_index_ + 1, count);
            const auto index_area = box.at(archive_index);
#ifndef ESP_PLATFORM
            landmark("archive.page_index", index_area, index);
#endif
            paint.label(index_area, index, accent());
        }
    }

    void compact_scape()
    {
        using namespace layout::compact_menu;
        compact_header(tr("造景", "Decor"));
        const auto count = static_cast<unsigned>(ecosystem.weeds().size());
        const auto capacity = static_cast<unsigned>(ecosystem.weed_capacity());
        char label[28];
        const auto height = static_cast<unsigned>(std::lround(ecosystem.weed_density() * 100));
        std::snprintf(label, sizeof(label), tr("水草 %u/%u  ·  高 %u%%", "Plants %u/%u · Height %u%%"), count, capacity, height);
        paint.label(box.at(waterweed_count), label, accent());
        button(box.at(waterweed_actions[0]), tr("− 一丛", "Remove"), Action::RemoveWeed, 0, 0, false, count == 0);
        button(box.at(waterweed_actions[1]), tr("+ 一丛", "Add"), Action::AddWeed, 0, 0, false, count >= capacity);
        button(box.at(waterweed_actions[2]), tr("修剪", "Trim"), Action::TrimWeeds, 0, 0, false, height <= 30);
        std::snprintf(label, sizeof(label), tr("主题 · %s ›", "Theme · %s ›"), tr(TT_THEMES[settings.theme].name_cn, TT_THEMES[settings.theme].name_en));
        compact_link(layout::compact_square::bottom, label, Page::Themes);
    }

    void compact_themes()
    {
        compact_header(tr("主题", "Themes"));
        for (unsigned i = 0; i < THEME_COUNT; ++i) {
            const auto area = box.at(layout::compact_menu::tiles[i]);
            const auto& theme = TT_THEMES[i];
            const bool down = bind(area, box.radius(), Action::Theme, i, 0, tr(theme.name_cn, themes_en[i]));
            const bool active = settings.theme == i;
            paint.box(area, active, down, box.radius());
            paint.theme_swatch({area.x + 7, area.y + 14, 26, 36}, theme);
            paint.label({area.x + 35, area.y, area.w - 38, area.h}, tr(theme.name_cn, themes_en[i]),
                        ink(down, active ? accent() : paint.theme.hud_text));
            if (paint.canvas && active) {
                paint.canvas->round_rect({area.x + area.w - 13, area.y + 6, 6, 6}, 3, ink(down, accent()));
            }
        }
    }

    void compact_tile(PixelRect tile, std::string_view title, std::string_view state, Action action,
                      unsigned index, int direction = 0, bool active = false)
    {
        const auto area = box.at(tile);
        const bool down = bind(area, box.radius(), action, index, direction, title);
        paint.box(area, active, down, box.radius());
        const int half = area.h / 2;
        paint.label({area.x, area.y + 4, area.w, half - 4}, title, ink(down, paint.theme.hud_text));
        paint.label({area.x, area.y + half, area.w, half - 4}, state, ink(down, accent()));
    }

    void compact_system()
    {
        using namespace layout::compact_menu;
        compact_header("");
        language_button(layout::compact_square::title);
        const char* status = network.online() ? tr("已连接", "Online") :
                             network.status() == NetworkClockStatus::Connecting ? tr("连接中", "Joining") :
                             network.has_saved_network() ? tr("连不上", "Failed") : tr("未配置", "Not set up");
        compact_tile(tiles[0], tr("网络", "Wi-Fi"), status, Action::OpenNetwork, 0);
        char value[32];
        format_clock(value, sizeof(value), local_minutes);
        compact_tile(tiles[1], tr("时钟", "Clock"), !settings.clock_enabled ? tr("关闭", "Off") : local_minutes ? value : tr("待校时", "Time not set"),
                     Action::OpenPage, static_cast<unsigned>(Page::Clock));
        if (menu.features_.prism) {
            std::snprintf(value, sizeof(value), "%u%%", settings.prism_viewport_scale);
            compact_tile(tiles[2], tr("棱镜", "Prism"), settings.prism_enabled ? value : tr("关闭", "Off"),
                         Action::OpenPage, static_cast<unsigned>(Page::Prism));
        }
        if (menu.features_.brightness) {
            const auto level = std::min<unsigned>(settings.brightness_level, kAutomaticBrightnessLevel);
            std::snprintf(value, sizeof(value), "%s %u%%", settings.prism_enabled ? tr("棱镜", "Prism") : tr(brightness_labels[level], brightness_en[level]),
                          brightness_for(settings, menu.features_, local_minutes));
            compact_tile(tiles[3], tr("亮度", "Brightness"), value, Action::OpenPage, static_cast<unsigned>(Page::Brightness));
        }
    }

    void compact_brightness()
    {
        const bool prism = settings.prism_enabled;
        compact_header(prism ? tr("棱镜亮度", "Brightness") : tr("亮度", "Brightness"));
        const unsigned selected = prism ? settings.prism_brightness_level : settings.brightness_level;
        const auto levels = prism ? std::size(kPrismBrightnessLevels) : brightness_labels.size();
        for (unsigned i = 0; i < levels; ++i) {
            char value[16];
            auto candidate = settings;
            candidate.brightness_level = static_cast<uint8_t>(i);
            const auto percent = prism ? kPrismBrightnessLevels[i] :
                                 brightness_for(candidate, menu.features_, local_minutes);
            std::snprintf(value, sizeof(value), "%u%%", static_cast<unsigned>(percent));
            const auto area = prism && i == 2 ? PixelRect{8, 149, 224, 64} : layout::compact_menu::tiles[i];
            compact_tile(area, tr(brightness_labels[i], brightness_en[i]), value, Action::Setting, Brightness, i, selected == i);
        }
    }

    void format_time_zone(char* buffer, size_t size) const
    {
        const int minutes = menu.pending_offset_.value_or(settings.utc_offset_minutes);
        const auto offset = std::abs(minutes);
        std::snprintf(buffer, size, box.compact_square ? "UTC%c%d:%02d" : "UTC%c%02d:%02d", minutes < 0 ? '-' : '+',
                      offset / 60, offset % 60);
    }

    void compact_clock()
    {
        using namespace layout::compact_menu;
        compact_header(tr("时钟设置", "Clock"));
        compact_tile(clock_enabled, local_minutes && !settings.ntp_enabled ? tr("手动时钟", "Manual clock") : tr("时钟", "Clock"),
                     settings.clock_enabled ? tr("开启", "On") : tr("关闭", "Off"), Action::Setting,
                     Clock, 0, settings.clock_enabled);
        const bool online = network.online();
        const bool sync = online && settings.ntp_enabled;
        const char* status = !online ? tr("未联网 ›", "Connect ›") : !sync ? tr("开启校时", "Sync time") : network.synchronized() ? tr("已校时", "Synced") :
                             network.status() == NetworkClockStatus::SyncFailed ? tr("校时失败", "Sync failed") : tr("校时中", "Syncing");
        compact_tile(clock_sync, tr("网络校时", "Time sync"), status, online ? Action::Setting : Action::OpenNetwork,
                     TimeSync, 0, sync);
        char hour[24];
        char minute[24];
        if (local_minutes) {
            std::snprintf(hour, sizeof(hour), tr("小时 %02u", "Hour %02u"), *local_minutes / 60);
            std::snprintf(minute, sizeof(minute), tr("分钟 %02u", "Minute %02u"), *local_minutes % 60);
        } else {
            std::snprintf(hour, sizeof(hour), "%s", tr("小时 --", "Hour --"));
            std::snprintf(minute, sizeof(minute), "%s", tr("分钟 --", "Minute --"));
        }
        char zone[20];
        char timezone[34];
        format_time_zone(zone, sizeof(zone));
        std::snprintf(timezone, sizeof(timezone), tr("时区 %s", "Time zone  %s"), zone);
#ifndef ESP_PLATFORM
        landmark("clock.digits", box.at(clock_time));
        landmark("clock.utc_offset", box.at(clock_zone), zone);
#endif
        compact_link(clock_hour, hour, Page::Hour);
        compact_link(clock_minute, minute, Page::Minute);
        compact_link(clock_zone, timezone, Page::TimeZone);
    }

    void compact_adjust_clock(SettingId setting)
    {
        using namespace layout::compact_menu;
        const bool timezone = setting == TimeZone;
        compact_header(timezone ? tr("调整时区", "Time zone") : setting == Hour ? tr("调整小时", "Set hour") : tr("调整分钟", "Set minute"));
        char value[24];
        if (timezone) {
            format_time_zone(value, sizeof(value));
        } else {
            format_clock(value, sizeof(value), local_minutes);
        }
        const auto area = box.at(clock_readout);
#ifndef ESP_PLATFORM
        landmark(timezone ? "clock.utc_offset" : "clock.digits", area, value);
#endif
        panel(area);
        auto readout = paint;
        readout.font = timezone || !local_minutes ? FontFace::UiLarge3x : FontFace::ClockSmall;
        readout.label(area, value, accent());
        if (paint.canvas && !timezone) {
            const int width = Canvas::measure(value, readout.font).x;
            const int digits = Canvas::measure(std::string_view(value, 2), readout.font).x;
            const int x = center_x(area) - width / 2 + (setting == Hour ? 0 : width - digits);
            paint.canvas->round_rect({x, area.y + area.h - 9, digits, 3}, 1, gold());
        }
        adjust(box.at(clock_decrease), setting, -1);
        adjust(box.at(clock_increase), setting, 1);
    }

    void compact_prism()
    {
        using namespace layout::compact_menu;
        compact_header(tr("棱镜", "Prism"));
        compact_tile(tiles[0], tr("棱镜", "Prism"), settings.prism_enabled ? tr("开启", "On") : tr("关闭", "Off"), Action::Setting,
                     Prism, 0, settings.prism_enabled);
        char viewport[16];
        std::snprintf(viewport, sizeof(viewport), "%u%% ›", settings.prism_viewport_scale);
        compact_tile(tiles[1], tr("视口大小", "Scale"), viewport, Action::OpenPage, static_cast<unsigned>(Page::PrismViewport));
        compact_tile(tiles[2], tr("水平镜像", "Flip X"), settings.prism_mirror_h ? tr("开启", "On") : tr("关闭", "Off"),
                     Action::Setting, MirrorHorizontal, 0, settings.prism_mirror_h);
        compact_tile(tiles[3], tr("垂直镜像", "Flip Y"), settings.prism_mirror_v ? tr("开启", "On") : tr("关闭", "Off"),
                     Action::Setting, MirrorVertical, 0, settings.prism_mirror_v);
        if (settings.prism_enabled) {
            paint.label(box.at({8, 216, 224, 22}), tr("长按 BOOT 1秒退出棱镜", "Hold BOOT 1s to exit"), gold());
        }
    }

    void compact_prism_viewport()
    {
        compact_header(tr("棱镜视口", "Scale"));
        const auto area = box.at(layout::compact_menu::prism_readout);
#ifndef ESP_PLATFORM
        char value[12];
        std::snprintf(value, sizeof(value), "%u%%", settings.prism_viewport_scale);
        const int line = Canvas::line_height(paint.font);
        landmark("prism.viewport_label", {area.x, area.y + area.h - line - 4, area.w, line}, value);
#endif
        paint.draw_prism_preview(area, board(), settings, ecosystem.elapsed());
        button(box.at(layout::compact_square::left_bottom), "−", Action::Setting, Viewport, -1, false, false, 0, true);
        button(box.at(layout::compact_square::right_bottom), "+", Action::Setting, Viewport, 1, false, false, 0, true);
    }

    void compact_content()
    {
        paint.font = FontFace::UiSmall;
#ifndef ESP_PLATFORM
        landmark("menu.drawer", box.drawer());
#endif
        switch (menu.page_) {
        case Page::LanguagePicker: language_picker(); break;
        case Page::Root: compact_home(); break;
        case Page::Biology: compact_biology(); break;
        case Page::Archive: compact_archive(); break;
        case Page::Scape: compact_scape(); break;
        case Page::Themes: compact_themes(); break;
        case Page::System: compact_system(); break;
        case Page::Brightness: compact_brightness(); break;
        case Page::Clock: compact_clock(); break;
        case Page::Hour: compact_adjust_clock(Hour); break;
        case Page::Minute: compact_adjust_clock(Minute); break;
        case Page::TimeZone: compact_adjust_clock(TimeZone); break;
        case Page::Prism: compact_prism(); break;
        case Page::PrismViewport: compact_prism_viewport(); break;
        }
        if (paint.canvas && menu.notice_ && ecosystem.elapsed() < menu.notice_until_) {
            const auto area = box.at(layout::compact_square::title);
            paint.box(area, false, false, box.radius());
            draw_wrapped(settings.language, paint, inset(area, 5, 7), menu.notice_, gold());
        }
    }

    void content()
    {
        if (paint.canvas && !box.wide) {
            paint.canvas->finish_background({0, 0, box.scale.w, box.scale.h}, paint.theme.menu_bg, 222);
        }
        if (box.compact_square) {
            compact_content();
            return;
        }
#ifndef ESP_PLATFORM
        landmark("menu.drawer", box.drawer(), {}, box.drawer_radius());
#endif
        if (paint.canvas && !box.round) {
            paint.canvas->round_outline(box.drawer(), box.drawer_radius(),
                                        mix565(paint.theme.menu_bg, paint.theme.hud_muted, 145));
        }
        if (menu.page_ == Page::LanguagePicker) {
            language_picker();
            return;
        }
        header();
        switch (menu.page_) {
        case Page::Archive: archive(); break;
        case Page::Clock: clock(); break;
        case Page::Prism: prism(); break;
        case Page::Root:
            switch (menu.tab_) {
            case Tab::Biology: biology(); break;
            case Tab::Scape: scape(); break;
            case Tab::System: system(); break;
            }
            break;
        default: break;
        }
        notice();
    }
};

TouchMenu::Selection TouchMenu::view(ViewTarget target, const BoardProfile& board, int w, int h,
                                    const Ecosystem& ecosystem, const Settings& settings,
                                    std::optional<unsigned> local_minutes,
                                    const NetworkClock& network,
                                    std::optional<Pixels> start, std::optional<Pixels> end) const
{
    const auto box = menu_layout(board, w, h);
#ifdef ESP_PLATFORM
    constexpr auto font = MenuLayout::compact ? FontFace::UiSmall : FontFace::UiLarge;
#else
    const auto font = board.ui.compact ? FontFace::UiSmall : FontFace::UiLarge;
#endif
    View view{*this, box, ecosystem, settings, local_minutes, network,
              {target.canvas, TT_THEMES[settings.theme], font, pressed_pos_, target.occlusion}, start, end};
    view.content();
    if (box.wide && view.release_selection.action != Action::None && view.release_selection != view.selection) {
        return {};
    }
    return view.selection;
}

void TouchMenu::set_features(Features features)
{
    features_ = features;
    if (!features_.touch) {
        language_setup_ = false;
        close();
    } else if (!features_.prism && (page_ == Page::Prism || page_ == Page::PrismViewport)) {
        page_ = Page::Root;
        cancel_press();
    }
}

void TouchMenu::begin_language_setup()
{
    if (features_.touch) {
        visible_ = true;
        language_setup_ = true;
        page_ = Page::LanguagePicker;
    }
}

void TouchMenu::open()
{
    visible_ = features_.touch;
}

void TouchMenu::open_clock()
{
    if (!features_.touch || language_setup_) {
        return;
    }
    visible_ = true;
    tab_ = Tab::System;
    page_ = Page::Clock;
    network_menu_.close();
    cancel_press();
    release_pending_.reset();
    notice_ = nullptr;
}

bool TouchMenu::prepare_background(Canvas& canvas, const BoardProfile& board, int w, int h,
                                   const Ecosystem& ecosystem, const Settings& settings,
                                   std::optional<unsigned> local_minutes, const NetworkClock& network) const
{
    if (!visible_) {
        return true;
    }
    if (language_setup_ || board.render.clear_tank_for_menu || network_menu_.active()) {
        return false;
    }
    if (board.hardware.is_amoled && !menu_layout(board, w, h).wide) {
        view({.occlusion = &canvas}, board, w, h, ecosystem, settings, local_minutes, network);
    }
    return true;
}

void TouchMenu::draw(Canvas& canvas, const BoardProfile& board, int w, int h,
                     const Ecosystem& ecosystem, const Settings& settings,
                     std::optional<unsigned> local_minutes, const NetworkClock& network) const
{
    if (!visible_) {
        return;
    }
    const auto& theme = TT_THEMES[settings.theme];
    if (network_menu_.active()) {
        network_menu_.draw(canvas, board, w, h, theme, press_start_, pressed_pos_, features_, {settings.language});
        return;
    }
    if (language_setup_ || board.render.clear_tank_for_menu) {
        canvas.full_view();
        canvas.clear(theme.menu_bg);
    }
    view({.canvas = &canvas}, board, w, h, ecosystem, settings, local_minutes, network);
}

void TouchMenu::draw_pair_code(Canvas& canvas, const BoardProfile& board, int w, int h, const Settings& settings,
                               unsigned code) const
{
    const auto box = menu_layout(board, w, h);
    const Translation tr{settings.language};
    if (box.compact_square) {
        using namespace layout::compact_menu;
        const auto& theme = TT_THEMES[settings.theme];
        const ControlPainter paint{&canvas, theme, FontFace::UiSmall, {}};
        canvas.full_view();
        paint.box(box.at(pairing_card));
        paint.label(box.at(pairing_title), tr("网页控制台配对", "Pair a browser"), theme.hud_text);
        char digits[5];
        std::snprintf(digits, sizeof(digits), "%04u", code % 10000);
        auto number = paint;
        number.font = FontFace::UiLarge3x;
        number.label(box.at(pairing_digits), digits, theme.slots[COLOR_SLOT_PRIMARY]);
        paint.label(box.at(pairing_validity), tr("60 秒内有效", "Valid for 60s"), theme.hud_muted);
        return;
    }
    const auto area = box.pair_code();
    const auto& theme = TT_THEMES[settings.theme];
    const auto accent = theme.slots[COLOR_SLOT_PRIMARY];
    canvas.full_view();
    canvas.round_rect(area, 12, theme.menu_card_bg);
    canvas.round_outline(area, 12, accent);
    const int cx = area.x + area.w / 2;
    canvas.centered(cx, area.y + 13, tr("网页配对码", "Pairing code"), FontFace::UiLarge, theme.hud_text);
    char digits[5];
    std::snprintf(digits, sizeof(digits), "%04u", code % 10000);
    canvas.centered(cx, area.y + 43, digits, FontFace::UiLarge3x, accent);
    canvas.centered(cx, area.y + 89, tr("60 秒内有效", "Valid for 60s"), FontFace::UiCompact, theme.hud_muted);
}

void TouchMenu::close()
{
    if (language_setup_) {
        cancel_press();
        return;
    }
    visible_ = false;
    pending_offset_.reset();
    page_ = Page::Root;
    network_menu_.close();
    cancel_press();
    release_pending_.reset();
    notice_ = nullptr;
}

void TouchMenu::release(Pixels start, Pixels end, const BoardProfile& board, int w, int h,
                        Ecosystem& ecosystem, Settings& settings, unsigned local_minutes,
                        NetworkClock& network)
{
    cancel_press();
    if (!visible_) {
        return;
    }
    const int dx = end.x - start.x;
    const int dy = end.y - start.y;
    const auto box = menu_layout(board, w, h);
    if (network_menu_.active()) {
        if (network_menu_.release(start, end, board, w, h, features_) == NetworkMenu::Navigation::CloseMenu) {
            close();
        }
        return;
    }
    const bool can_swipe_close = !box.wide || (page_ == Page::Root &&
        box.at(box.geometry().header.band).contains(start.x, start.y));
    if (can_swipe_close && dy >= (box.wide ? 48 : 36) && dy > std::abs(dx)) {
        close();
        return;
    }
    const ControlShape drawer{box.drawer(), box.drawer_radius()};
    const auto inside = [&](Pixels point) { return drawer.contains(point); };
    const bool browse_species = page_ != Page::LanguagePicker &&
        (box.compact_square ? page_ == Page::Biology || page_ == Page::Archive : tab_ == Tab::Biology);
    constexpr int swipe_distance = 32;
    if (browse_species && std::abs(dx) >= swipe_distance && std::abs(dx) > std::abs(dy) && inside(start)) {
        const int direction = dx > 0 ? -1 : 1;
        activate({page_ == Page::Archive ? Action::Archive : Action::Species, 0, direction},
                 ecosystem, settings, local_minutes, network, box.compact_square);
        return;
    }
    const int tap_slop = box.wide ? 24 : 18;
    const int distance_sq = dx * dx + dy * dy;
    const bool beyond_tap = distance_sq >= tap_slop * tap_slop;
    if (beyond_tap && (!box.compact_square || !browse_species || distance_sq >= swipe_distance * swipe_distance)) {
        return;
    }
    if (!box.wide && !inside(start) && !inside(end)) {
        close();
    } else {
        const auto selected = view({}, board, w, h, ecosystem, settings, local_minutes, network, start, end);
        if (!beyond_tap || selected.action == Action::Species || selected.action == Action::Archive) {
            activate(selected, ecosystem, settings, local_minutes, network, box.compact_square);
        }
    }
}

void TouchMenu::activate(Selection selection, Ecosystem& ecosystem, Settings& settings,
                         unsigned local_minutes, NetworkClock& network, bool compact_square)
{
    const Translation tr{settings.language};
    const auto id = static_cast<SpeciesId>(selection.index);
    const int direction = selection.direction;
    const auto notify = [this, &ecosystem](const char* message) {
        notice_ = message;
        notice_until_ = ecosystem.elapsed() + 2.2;
    };
    switch (selection.action) {
    case Action::None:
        return;
    case Action::ApplyZone:
        settings.utc_offset_minutes = pending_offset_.value_or(settings.utc_offset_minutes);
        pending_offset_.reset();
        return;
    case Action::CancelZone:
        pending_offset_.reset();
        return;
    case Action::Close:
        close();
        return;
    case Action::Tab:
        release_pending_.reset();
        tab_ = static_cast<Tab>(selection.index);
        notice_ = nullptr;
        return;
    case Action::OpenNetwork:
        network_menu_.open(network, compact_square);
        return;
    case Action::ChooseLanguage:
        settings.language = selection.index ? Language::English : Language::Chinese;
        if (language_setup_) {
            language_setup_ = false;
            language_setup_completed_ = true;
            close();
        } else {
            page_ = language_return_;
            notice_ = nullptr;
        }
        return;
    case Action::OpenPage:
        if (static_cast<Page>(selection.index) == Page::LanguagePicker) {
            language_return_ = page_;
            notice_ = nullptr;
        }
        page_ = static_cast<Page>(selection.index);
        if (compact_square) {
            release_pending_.reset();
            notice_ = nullptr;
        }
        return;
    case Action::Species:
        release_pending_.reset();
        species_ = direction ? cycle(species_, SPECIES_COUNT, direction) : selection.index;
        notice_ = nullptr;
        return;
    case Action::Group:
        release_pending_.reset();
        species_ = cycle(species_ / strip_slots, strip_groups, 1) * strip_slots;
        notice_ = nullptr;
        return;
    case Action::Detail:
        release_pending_.reset();
        page_ = Page::Archive;
        archive_index_ = 0;
        return;
    case Action::Back:
        if (compact_square) {
            switch (page_) {
            case Page::Archive: page_ = Page::Biology; break;
            case Page::Themes: page_ = Page::Scape; break;
            case Page::Clock:
            case Page::Prism:
            case Page::Brightness: page_ = Page::System; break;
            case Page::Hour:
            case Page::Minute:
            case Page::TimeZone: page_ = Page::Clock; break;
            case Page::PrismViewport: page_ = Page::Prism; break;
            default: page_ = Page::Root; break;
            }
            release_pending_.reset();
            notice_ = nullptr;
        } else {
            page_ = Page::Root;
        }
        return;
    case Action::Archive: {
        const auto count = count_species(ecosystem, static_cast<SpeciesId>(species_));
        if (count > 1) {
            archive_index_ = cycle(archive_index_, count, direction);
        }
        return;
    }
    case Action::AddFish: {
        const auto result = ecosystem.stock_fish(id);
        if (result == FishStock::Available) {
            release_pending_.reset();
            notice_ = nullptr;
        } else {
            Ecosystem::format_fish_stock(result, id, notice_buffer_, sizeof(notice_buffer_), tr);
            notify(notice_buffer_);
        }
        return;
    }
    case Action::RemoveFish: {
        const auto* fish = ecosystem.newest_fish(id);
        if (!fish) {
            release_pending_.reset();
            return;
        }
        const auto now = ecosystem.elapsed();
        if (fish->age_seconds >= kFishReleaseConfirmationAge && (release_pending_ != id || now >= release_until_)) {
            release_pending_ = id;
            release_until_ = now + release_confirmation_seconds;
            notice_ = nullptr;
            return;
        }
        std::snprintf(notice_buffer_, sizeof(notice_buffer_), tr("%s回到大海了", "%s is free"), tr(TT_PERSONALITY_TAGS[fish->personality], TT_PERSONALITY_EN[fish->personality]));
        ecosystem.depart_fish(fish - ecosystem.fish().data());
        release_pending_.reset();
        notify(notice_buffer_);
        return;
    }
    case Action::Unlock:
        if (ecosystem.unlock(id)) {
            notify(compact_square ? tr("可投放", "Unlocked") : tr("物种已解锁", "Unlocked"));
        } else {
            notify(tr("点数不足", "Need more ◆"));
        }
        return;
    case Action::AddWeed:
        ecosystem.add_weed();
        return;
    case Action::RemoveWeed:
        if (!ecosystem.weeds().empty()) {
            ecosystem.remove_weed(ecosystem.weeds().size() - 1);
        }
        return;
    case Action::TrimWeeds:
        if (compact_square && std::lround(ecosystem.weed_density() * 100) <= 30) {
            return;
        }
        ecosystem.trim_weeds(false);
        notify(tr("水草已修剪", "Trimmed"));
        return;
    case Action::Theme:
        settings.theme = static_cast<uint8_t>(selection.index);
        return;
    case Action::Setting:
        break;
    }

    switch (static_cast<SettingId>(selection.index)) {
    case Prism:
        settings.prism_enabled = !settings.prism_enabled;
        if (settings.prism_enabled && !compact_square) {
            notify(tr(prism_exit_hint.data(), prism_exit_hint_en.data()));
        } else {
            notice_ = nullptr;
        }
        break;
    case MirrorHorizontal: settings.prism_mirror_h = !settings.prism_mirror_h; break;
    case MirrorVertical: settings.prism_mirror_v = !settings.prism_mirror_v; break;
    case Viewport:
        settings.prism_viewport_scale = static_cast<uint8_t>(std::clamp(settings.prism_viewport_scale + direction * 5,
                                                                       70, 100));
        break;
    case Clock: settings.clock_enabled = !settings.clock_enabled; break;
    case SmartNight: settings.smart_night = !settings.smart_night; break;
    case Hour:
    case Minute: {
        const int delta = direction * (selection.index == Hour ? 60 : 1);
        settings.clock_minutes = (static_cast<int>(local_minutes) + minutes_per_day + delta) % minutes_per_day;
        if (settings.ntp_enabled) {
            settings.ntp_enabled = false;
            notify(compact_square ? tr("手动调时", "Manual") : tr("无线校时已关闭", "Time sync off"));
        }
        ++clock_edit_revision_;
        break;
    }
    case TimeSync: settings.ntp_enabled = !settings.ntp_enabled; break;
    case TimeZone: {
        const int current = pending_offset_.value_or(settings.utc_offset_minutes);
        const int next = std::clamp(current + direction * 15, -12 * 60, 14 * 60);
        if (next == settings.utc_offset_minutes) {
            pending_offset_.reset();
        } else {
            pending_offset_ = static_cast<int16_t>(next);
        }
        break;
    }
    case Sonar: settings.sonar_visible = !settings.sonar_visible; break;
    case Brightness:
        if (compact_square && settings.prism_enabled) {
            settings.prism_brightness_level = static_cast<uint8_t>(direction);
        } else {
            settings.brightness_level = static_cast<uint8_t>(direction);
        }
        break;
    }
}

}
