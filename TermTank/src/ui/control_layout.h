#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>

#include "board_description.h"
#include "control_shape.h"
#include "render/canvas_rgb565.h"
#include "render/creatures.h"
#include "sys/storage_nvs.h"

namespace tt {

inline int center_x(PixelRect area) { return area.x + area.w / 2; }
inline int center_y(PixelRect area) { return area.y + area.h / 2; }

inline PixelRect inset(PixelRect area, int x, int y)
{
    return {area.x + x, area.y + y, area.w - 2 * x, area.h - 2 * y};
}

inline std::string_view fitting_prefix(std::string_view text, int width, FontFace font)
{
    while (!text.empty() && Canvas::measure(text, font).x > width) {
        size_t end = text.size() - 1;
        while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) {
            --end;
        }
        text = text.substr(0, end);
    }
    return text;
}

inline bool hits(PixelRect area, std::optional<Pixels> at)
{
    return at && area.contains(at->x, at->y);
}

inline bool rounded_contains(PixelRect area, int radius, Pixels at)
{
    return ControlShape{area, radius}.contains(at);
}

struct BoardLayout {
    const BoardProfile& board;
    int w;
    int h;

    PixelRect rect(int x, int y, int width, int height) const
    {
        const int left = x * w / board.ui.ref_width;
        const int top = y * h / board.ui.ref_height;
        return {left, top, (x + width) * w / board.ui.ref_width - left,
                (y + height) * h / board.ui.ref_height - top};
    }
};

enum class ArcState { Locked, Unlocked, Present, Selected };

struct ControlPainter {
    Canvas* canvas;
    const ThemePalette& theme;
    FontFace font;
    std::optional<Pixels> pressed;
    Canvas* occlusion{};

    void box(PixelRect area, bool active = false, bool down = false, int radius = 8) const
    {
        if (occlusion) {
            occlusion->occlude_round_rect(area, radius);
        } else if (canvas) {
            const auto panel = mix565(theme.menu_bg, theme.menu_card_bg, 180);
            const auto fill = down ? theme.menu_card_active
                            : active ? mix565(panel, theme.menu_card_active, 46)
                                     : panel;
            const auto border = active || down ? theme.menu_card_active
                                               : mix565(panel, theme.hud_muted, 140);
            canvas->round_rect(area, radius, fill);
            canvas->round_outline(area, radius, border);
        }
    }

#ifndef ESP_PLATFORM
    void inspect_label(PixelRect area, std::string_view value, int alignment) const
    {
        if (!control_inspection_sink.measure_text || value.empty()) {
            return;
        }
        const auto size = Canvas::measure(value, font);
        const int x = alignment == 0 ? center_x(area) - size.x / 2 :
                      alignment < 0 ? area.x : area.x + area.w - size.x;
        const PixelRect bounds{x, center_y(area) - Canvas::line_height(font) / 2, size.x, size.y};
        describe_control({.id = "layout.text", .label = value, .geometry = {{bounds, 0}, {area, 0}, canvas->current_view()},
                          .enabled = false, .landmark = true});
    }
#endif

    void label(PixelRect area, std::string_view value, uint16_t color) const
    {
        if (canvas) {
#ifndef ESP_PLATFORM
            inspect_label(area, value, 0);
#endif
            canvas->centered(center_x(area), center_y(area) - Canvas::line_height(font) / 2, value, font, color);
        }
    }

    void label_left(PixelRect area, std::string_view value, uint16_t color) const
    {
        if (canvas) {
#ifndef ESP_PLATFORM
            inspect_label(area, value, -1);
#endif
            canvas->text({area.x, center_y(area) - Canvas::line_height(font) / 2}, value, font, color);
        }
    }

    void label_right(PixelRect area, std::string_view value, uint16_t color) const
    {
        if (canvas) {
#ifndef ESP_PLATFORM
            inspect_label(area, value, 1);
#endif
            const int width = Canvas::measure(value, font).x;
            canvas->text({area.x + area.w - width, center_y(area) - Canvas::line_height(font) / 2}, value, font, color);
        }
    }

    void button(PixelRect area, std::string_view value, bool active = false, bool muted = false, int radius = 8) const
    {
        const bool down = pressed && rounded_contains(area, radius, *pressed);
        if (occlusion) {
            occlusion->occlude_round_rect(area, radius);
        } else if (canvas) {
            const auto fill = down ? theme.menu_card_active
                            : active ? mix565(theme.menu_card_bg, theme.menu_card_active, 48)
                            : muted ? mix565(theme.menu_bg, theme.menu_card_bg, 140)
                                    : theme.menu_card_bg;
            const auto border = active || down ? theme.menu_card_active
                              : muted ? mix565(theme.menu_bg, theme.hud_muted, 80)
                                      : mix565(theme.menu_card_bg, theme.hud_muted, 185);
            canvas->round_rect(area, radius, fill);
            canvas->round_outline(area, radius, border);
        }
        const auto color = down ? theme.menu_bg
                         : active ? theme.menu_card_active
                         : muted ? mix565(theme.hud_muted, theme.hud_text, 110)
                                 : theme.hud_text;
        label(area, value, color);
    }

    void reticle_corners(PixelRect area, int len, uint16_t color) const
    {
        if (!canvas) {
            return;
        }
        const int right = area.x + area.w - 1;
        const int bottom = area.y + area.h - 1;
        canvas->line({area.x, area.y}, {area.x + len, area.y}, color);
        canvas->line({area.x, area.y}, {area.x, area.y + len}, color);
        canvas->line({right, area.y}, {right - len, area.y}, color);
        canvas->line({right, area.y}, {right, area.y + len}, color);
        canvas->line({area.x, bottom}, {area.x + len, bottom}, color);
        canvas->line({area.x, bottom}, {area.x, bottom - len}, color);
        canvas->line({right, bottom}, {right - len, bottom}, color);
        canvas->line({right, bottom}, {right, bottom - len}, color);
    }

    void signal(PixelRect area, unsigned bars) const
    {
        if (!canvas) {
            return;
        }
        const int step = area.w / 4;
        const auto unlit = mix565(theme.menu_bg, theme.hud_muted, 96);
        for (unsigned i = 0; i < 4; ++i) {
            const int h = area.h * (static_cast<int>(i) + 1) / 4;
            canvas->rect({area.x + static_cast<int>(i) * step, area.y + area.h - h, step - 2, h},
                         i < bars ? theme.menu_card_active : unlit);
        }
    }

    void led_strip(PixelRect area, bool on, bool down) const
    {
        if (!canvas) {
            return;
        }
        const auto color = down ? theme.menu_bg
                         : on ? theme.menu_card_active
                              : mix565(theme.menu_card_bg, theme.hud_muted, 145);
        if (on && !down) {
            canvas->round_rect(inset(area, -2, -2), 4, color, 55);
        }
        canvas->round_rect(area, 2, color);
    }

    void led_button(PixelRect area, std::string_view value, bool on, int radius = 8, bool compact = false) const
    {
        if (!canvas) {
            return;
        }
        const bool down = pressed && rounded_contains(area, radius, *pressed);
        box(area, on, down, radius);
        if (on && !down) {
            canvas->round_outline(inset(area, 1, 1), radius - 1, theme.menu_card_active);
        }

        const int height = std::min(area.h - 20, compact ? 22 : 34);
        led_strip({area.x + (compact ? 11 : 16), center_y(area) - height / 2, compact ? 5 : 6, height}, on, down);

        area.x += compact ? 5 : 7;
        const auto text_color = down ? theme.menu_bg
                              : on ? theme.menu_card_active
                                   : mix565(theme.hud_muted, theme.hud_text, 180);
        label(area, value, text_color);
    }

    void seaweed_meter(PixelRect area, int percent, int segments = 14) const
    {
        if (!canvas || segments <= 0) {
            return;
        }
        const int lit = (std::clamp(percent, 0, 100) * segments + 50) / 100;
        constexpr int gap = 5;
        const int bar_width = area.w - (segments - 1) * gap;
        const auto unlit = mix565(theme.menu_bg, theme.hud_muted, 76);
        for (int i = 0; i < segments; ++i) {
            const int offset = i * bar_width / segments;
            const int width = (i + 1) * bar_width / segments - offset;
            const auto color = i < lit ? mix565(theme.seaweed_base, theme.seaweed_tip,
                                                i * 255 / std::max(1, segments - 1))
                                       : unlit;
            canvas->round_rect({area.x + offset + i * gap, area.y, width, area.h}, 2, color);
        }
    }

    void theme_swatch(PixelRect area, const ThemePalette& preview) const
    {
        if (!canvas) {
            return;
        }
        canvas->round_rect(area, 5, preview.bg_lcd_bottom);
        canvas->round_outline(area, 5, mix565(preview.bg_lcd_bottom, preview.menu_card_active, 140));

        constexpr int gap = 2;
        constexpr int pad = 5;
        constexpr int slots[]{COLOR_SLOT_PRIMARY, COLOR_SLOT_ACCENT, COLOR_SLOT_CORAL};
        constexpr int height_percent[]{74, 50, 64};
        const int width = (area.w - 2 * (pad + gap)) / 3;
        const int start = center_x(area) - (3 * width + 2 * gap) / 2;
        for (int i = 0; i < 3; ++i) {
            const int height = (area.h - 2 * pad) * height_percent[i] / 100;
            canvas->round_rect({start + i * (width + gap), area.y + area.h - pad - height, width, height},
                               1, preview.slots[slots[i]]);
        }
    }

    void radial_arc_ring(Pixels center, int radius, std::span<const ArcState> segments = {}) const
    {
        if (!canvas) {
            return;
        }
        if (segments.empty()) {
            const int size = 2 * radius + 1;
            canvas->round_outline({center.x - radius, center.y - radius, size, size}, radius,
                                  mix565(theme.menu_bg, theme.hud_muted, 115));
            return;
        }

        constexpr float sweep = 280.0f;
        constexpr float gap = 3.5f;
        constexpr float rad = std::numbers::pi_v<float> / 180.0f;
        constexpr int samples = 13;
        const float segment_angle = (sweep - gap * (segments.size() - 1)) / segments.size();
        float angle = (-sweep / 2 - 90.0f) * rad;
        for (const auto state : segments) {
            const auto color = state == ArcState::Selected ? theme.menu_card_active
                             : state == ArcState::Present ? mix565(theme.menu_bg, theme.menu_card_active, 166)
                             : state == ArcState::Unlocked ? mix565(theme.menu_bg, theme.hud_text, 89)
                                                           : mix565(theme.menu_bg, theme.hud_muted, 89);
            const float width = state == ArcState::Selected ? 7.0f : state == ArcState::Present ? 4.5f : 2.5f;
            Point points[samples];
            for (int i = 0; i < samples; ++i) {
                const float at = angle + (segment_angle * i / (samples - 1)) * rad;
                points[i] = {center.x + radius * std::cos(at), center.y + radius * std::sin(at)};
            }
            canvas->polyline(points, samples, width, color, 255, state == ArcState::Selected);
            angle += (segment_angle + gap) * rad;
        }
    }

    void draw_prism_preview(PixelRect area, const BoardProfile& board, const Settings& settings, double time) const
    {
        if (!canvas) {
            return;
        }
        const bool round = board.hardware.shape == SCREEN_SHAPE_ROUND;
        const int radius = board.ui.compact ? 7 : round ? 12 : 8;
        const int line = Canvas::line_height(font);
        constexpr int pad = 8;
        const int max_height = area.h - 2 * pad - line;
        const int screen_h = std::min(max_height, (area.w - 2 * pad) * board.ui.ref_height / board.ui.ref_width);
        if (screen_h <= 0) {
            return;
        }
        const int screen_w = screen_h * board.ui.ref_width / board.ui.ref_height;
        const PixelRect frame{center_x(area) - screen_w / 2,
                              area.y + pad + (max_height - screen_h) / 2, screen_w, screen_h};
        const int base_width = board.scene.prism_square_crop ? screen_h : screen_w;
        const int view_w = base_width * settings.prism_viewport_scale / 100;
        const int view_h = screen_h * settings.prism_viewport_scale / 100;
        const PixelRect view{center_x(frame) - view_w / 2, center_y(frame) - view_h / 2, view_w, view_h};

        const auto shade = mix565(0, theme.menu_bg, 120);
        canvas->round_rect(area, radius, shade);
        canvas->round_outline(area, radius, mix565(shade, theme.hud_muted, 178));
        canvas->round_rect(frame, round ? screen_h / 2 : 3, 0);
        canvas->round_outline(frame, round ? screen_h / 2 : 3, mix565(shade, theme.hud_muted, 153));
        canvas->round_rect(view, round ? view_h / 2 : 3, mix565(shade, theme.menu_card_active, 30));
        canvas->round_outline(view, round ? view_h / 2 : 3, theme.menu_card_active);

        const auto& species = TT_SPECIES[SPECIES_SILVERFISH];
        const auto face = board.ui.compact ? FontFace::EcoSmall : FontFace::EcoLarge;
        const float unit = static_cast<float>(Canvas::advance('o', face));
        const Point extent = specimen_half_extent(species.id, unit);
        const float fit = std::min({1.0f, view_w * 0.76f / (2.0f * extent.x),
                                  view_h * 0.64f / (2.0f * extent.y)});
        const CreaturePose pose{
            .center = {static_cast<float>(center_x(view)), static_cast<float>(center_y(view))},
            .unit = unit,
            .size = fit,
            .pitch = 0.15f,
            .beat = std::sin(static_cast<float>(time) * 4.0f),
            .time = static_cast<float>(time),
        };
        const CreatureColors colors{
            .body = theme.slots[species.color_slot],
            .accent = theme.slots[species.accent_slot],
            .detail = theme.hud_text,
            .eye = theme.hud_text,
        };
        canvas->viewport(view, settings.prism_mirror_h, settings.prism_mirror_v);
        draw_creature(*canvas, species.id, pose, colors, face, true);
        canvas->full_view();

        const Translation tr{settings.language};
        const char* full_mode = settings.prism_mirror_h && settings.prism_mirror_v ? tr("⇄水平 ⇅垂直", "Flip X+Y")
                              : settings.prism_mirror_h ? tr("⇄水平", "Flip X")
                              : settings.prism_mirror_v ? tr("⇅垂直", "Flip Y") : tr("→正常", "Normal");
        const char* compact_mode = settings.prism_mirror_h && settings.prism_mirror_v ? "⇄⇅"
                                 : settings.prism_mirror_h ? "⇄"
                                 : settings.prism_mirror_v ? "⇅" : "→";
        char status[48];
        std::snprintf(status, sizeof(status), "%s · %u%%", full_mode, settings.prism_viewport_scale);
        if (Canvas::measure(status, font).x > area.w - 2 * pad) {
            std::snprintf(status, sizeof(status), "%s %u%%", compact_mode, settings.prism_viewport_scale);
        }
        label({area.x, area.y + area.h - line - pad / 2, area.w, line}, status, theme.menu_card_active);
    }
};

}
