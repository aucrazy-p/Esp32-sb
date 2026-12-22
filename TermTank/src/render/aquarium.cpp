#include "aquarium.h"

#include "creatures.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string_view>

namespace tt {
namespace {

constexpr float pi = std::numbers::pi_v<float>;
constexpr auto companion_gold = TT_RGB565(255, 209, 102);
constexpr auto companion_coral = TT_RGB565(255, 93, 143);

int round_pixel(float value)
{
    return static_cast<int>(std::lround(value));
}

Pixels pixel(Vec value)
{
    return {round_pixel(value.x), round_pixel(value.y)};
}

unsigned opacity(float amount)
{
    return static_cast<unsigned>(std::clamp(amount, 0.f, 1.f) * 255.f);
}

uint16_t particle_color(const Particle& particle, const ThemePalette& theme)
{
    switch (particle.kind) {
    case ParticleKind::Food: return particle.gold ? companion_gold : theme.food_color;
    case ParticleKind::Debris: return theme.seaweed_tip;
    case ParticleKind::Feedback:
        return particle.glyph[0] == '+' ? theme.slots[COLOR_SLOT_GOLD] : theme.slots[COLOR_SLOT_CORAL];
    case ParticleKind::Trail: return theme.slots[particle.variant == 1 ? COLOR_SLOT_GOLD : COLOR_SLOT_ACCENT];
    case ParticleKind::Monologue: return theme.hud_text;
    case ParticleKind::Bubble:
    case ParticleKind::Splash:
    case ParticleKind::MealBubble: return theme.bubble_color;
    }
    return theme.bubble_color;
}

struct Drift {
    Pixels origin{};
    PixelFraction fraction{};

    Pixels nearest() const
    {
        return {origin.x + (fraction.x >= 128), origin.y + (fraction.y >= 128)};
    }
};

struct DriftPattern {
    int radius;
    unsigned vertical_step_sec;
};

constexpr DriftPattern clock_drift{6, 31};
constexpr DriftPattern weed_drift{4, 79};

Drift pixel_shift(const Ecosystem& ecosystem, const BoardProfile& profile, DriftPattern pattern)
{
    const unsigned interval = profile.render.pixel_shift_interval_sec;
    const int radius = pattern.radius;
    if (!profile.hardware.is_amoled || !interval || !radius) {
        return {};
    }
    const auto axis = [&](unsigned seconds) {
        const auto time = ecosystem.running_seconds();
        const int step = (time / seconds + radius) % (4 * radius);
        const float phase = (time % seconds + ecosystem.fraction_of_second()) / seconds;
        const float progress = seconds < interval ? phase : std::clamp((phase - .25f) * 2.f, 0.f, 1.f);
        const int part = round_pixel(progress * 256.f);
        return step < 2 * radius ? (step - radius) * 256 + part : (3 * radius - step) * 256 - part;
    };
    const int x = axis(interval);
    const int y = axis(pattern.vertical_step_sec);
    return {{x >> 8, y >> 8}, {static_cast<uint8_t>(x), static_cast<uint8_t>(y)}};
}

void background(Canvas& canvas, const BoardProfile& profile, int w, int h,
                const ThemePalette& theme, bool prism)
{
    canvas.full_view();
    canvas.clear(prism ? 0 : theme.bg_amoled);
    if (prism || !profile.render.use_water_gradient) {
        return;
    }
    for (int y = 0; y < h; ++y) {
        auto color = mix565(theme.bg_lcd_top, theme.bg_lcd_bottom, 255 * y / std::max(1, h - 1));
        if (y % 4 == 0) {
            color = mix565(color, theme.scanline_tint, 36);
        }
        canvas.rect({0, y, w, 1}, color);
    }
}

void surface(Canvas& canvas, PixelRect viewport, bool round, bool gradient, bool caustics,
             const ThemePalette& theme, Daypart daypart, double elapsed)
{
    constexpr int step = 4;
    constexpr float frequency = 0.045f;
    const float sine_step = std::sin(step * frequency);
    const float cosine_step = std::cos(step * frequency);
    const int center_x = viewport.x + viewport.w / 2;
    const int reach = round ? static_cast<int>(std::sqrt(6.f * viewport.w)) + step : viewport.w;
    const int left = viewport.x + std::max(0, (center_x - reach - viewport.x) / step * step);
    const int right = std::min(viewport.x + viewport.w, center_x + reach);
    const float phase = left * frequency + static_cast<float>(std::fmod(elapsed, 2.0 * pi / 1.6) * 1.6);
    float sine = std::sin(phase);
    float cosine = std::cos(phase);
    const auto height = [&](float value) { return viewport.y + static_cast<int>(4.5f + 1.6f * value); };
    const bool dusk = daypart == Daypart::Dusk;
    const auto ink = theme.slots[dusk ? COLOR_SLOT_GOLD : COLOR_SLOT_SECONDARY];
    const unsigned alpha = dusk ? 128 : caustics ? 150 : 90;
    const uint16_t color = gradient ? ink : mix565(theme.bg_amoled, ink, alpha);
    const unsigned draw_alpha = gradient ? alpha : 255;
    int start = left;
    int y = height(sine);
    for (int x = left + step; x <= right; x += step) {
        const float next_sine = sine * cosine_step + cosine * sine_step;
        cosine = cosine * cosine_step - sine * sine_step;
        sine = next_sine;
        const int next_y = height(sine);
        if (next_y != y) {
            const int midpoint = x - step / 2;
            canvas.rect({start, y, midpoint - start, 1}, color, draw_alpha);
            start = midpoint;
            y = next_y;
        }
    }
    canvas.rect({start, y, right - start, 1}, color, draw_alpha);
    if (caustics) {
        constexpr int count = 9;
        const float t = static_cast<float>(elapsed);
        for (int i = 0; i < count; ++i) {
            const float phase = i * 1.7f;
            const unsigned shine = opacity(std::sin(t * 1.3f + phase) * 0.35f);
            if (shine == 0) {
                continue;
            }
            const int x = viewport.x + (2 * i + 1) * viewport.w / (2 * count) +
                          round_pixel(6.f * std::sin(t * 0.22f + phase));
            const int depth = 10 + (i * 13) % 35;
            canvas.rect({x, viewport.y + 5 + depth, i % 2 == 0 ? 2 : 4, 1}, ink, shine);
        }
    }
}

void plankton(Canvas& canvas, const Ecosystem& ecosystem, bool round, uint16_t color)
{
    constexpr int count = 12;
    const auto water = ecosystem.water_bounds();
    const float t = static_cast<float>(ecosystem.elapsed());
    for (int i = 0; i < count; ++i) {
        const float phase = i * 2.399963f;
        const float x = water.x + water.w * (((i * 7) % count + .5f) / count);
        const float floor = ecosystem.floor_at(x);
        const float top = round ? water.y + water.h - (floor - water.y) : water.y;
        const float depth = floor - top;
        const float speed = 3.f + ((i * 5) % 11) * .4f;
        const float offset = depth * (((i * 5) % count + .5f) / count);
        const float y = top + std::fmod(offset + t * speed, depth);
        const float sway = 4.f * std::sin(t * .5f + phase);
        const float alpha = .38f * (.6f + .4f * std::sin(t * 2.f + phase));
        canvas.rect({round_pixel(x + sway), round_pixel(y), 2, 2}, color, opacity(alpha));
    }
}

void sand(Canvas& canvas, const Ecosystem& ecosystem, const BoardProfile& profile,
          const ThemePalette& theme, Pixels shift, FontFace face, bool prism)
{
    const Rect water = ecosystem.water_bounds();
    const Rect vp = ecosystem.viewport();
    const int line_height = Canvas::line_height(face);
    const unsigned alpha = prism ? 140 : 180;
    constexpr std::string_view grains[] = {".", ",", "~", "_", "·"};
    if (profile.hardware.shape == SCREEN_SHAPE_ROUND) {
        const float radius = std::min(vp.w, vp.h) / 2.f - 11.f;
        constexpr int grain_count = 42;
        for (int i = 0; i < grain_count; ++i) {
            const float angle = pi * (.10f + .80f * i / (grain_count - 1));
            const float distance = radius - (i * 13 % 9);
            const int x = round_pixel(vp.x + vp.w / 2.f + std::cos(angle) * distance) + shift.x;
            const int y = round_pixel(vp.y + vp.h / 2.f + std::sin(angle) * distance) + shift.y;
            canvas.centered(x, y - line_height / 2, grains[i % 5], face, theme.sand_color, alpha);
        }
        return;
    }

    const int floor = round_pixel(water.y + water.h) + shift.y;
    const int left = round_pixel(water.x) + shift.x;
    const int right = left + round_pixel(water.w);
    for (int i = 0, x = left; x < right; ++i, x += 10 + (i * 13 % 16)) {
        const int y = floor + 2 + (i * 23 % 11);
        canvas.centered(x, y - line_height / 2, grains[i % 5], face, theme.sand_color, alpha);
    }
    if (profile.scene.has_wide_aquascape && !prism) {
        constexpr std::string_view reef =
            "     _/\\__\n"
            "   _/:::::\\_\n"
            "  /::/   \\::\\\n"
            " /::|     |::\\\n"
            "/:::|     |:::\\\n"
            "####|_____|####";
        canvas.text({12 * round_pixel(vp.w) / profile.ui.ref_width, floor - 6 * line_height + 6},
                    reef, face, theme.sand_color, 225);
    }
}

void sonar(Canvas& canvas, int w, int h, const ThemePalette& theme, double elapsed, Pixels shift)
{
    constexpr float turn = 2.f * pi;
    constexpr int tick_count = 24;
    constexpr int sweep_segments = 14;
    constexpr float sweep_step = .045f;
    constexpr float tick_wake = .6f;
    const float radius = std::min(w, h) / 2.f - 7.f;
    const int cx = w / 2 + shift.x;
    const int cy = h / 2 + shift.y;
    const float head = static_cast<float>(std::fmod(elapsed, 8.0) / 8.0) * turn;
    const uint16_t highlight = theme.slots[COLOR_SLOT_PRIMARY];
    static const auto directions = [] {
        std::array<Point, tick_count> result{};
        for (int i = 0; i < tick_count; ++i) {
            const float angle = turn * i / tick_count;
            result[i] = {std::cos(angle), std::sin(angle)};
        }
        return result;
    }();
    const auto point = [cx, cy](Point direction, float r) {
        return Point{cx + direction.x * r, cy + direction.y * r};
    };
    for (int i = 0; i < tick_count; ++i) {
        const float angle = turn * i / tick_count;
        const float behind = head >= angle ? head - angle : head - angle + turn;
        const float inner = radius - (i % 6 == 0 ? 9.f : 4.f);
        const auto direction = directions[i];
        if (behind < tick_wake) {
            canvas.stroke(point(direction, inner), point(direction, radius), 1.5f, highlight,
                          opacity(.9f * (1.f - behind / tick_wake)));
        } else {
            canvas.line({cx + round_pixel(direction.x * inner), cy + round_pixel(direction.y * inner)},
                        {cx + round_pixel(direction.x * radius), cy + round_pixel(direction.y * radius)},
                        theme.hud_muted, 139);
        }
    }

    const float sine_step = std::sin(sweep_step);
    const float cosine_step = std::cos(sweep_step);
    Point direction{std::cos(head), std::sin(head)};
    auto tip = point(direction, radius - 2.f);
    for (int i = 0; i < sweep_segments; ++i) {
        direction = {direction.x * cosine_step + direction.y * sine_step,
                     direction.y * cosine_step - direction.x * sine_step};
        const auto tail = point(direction, radius - 2.f);
        canvas.stroke(tail, tip, 2.f, highlight, opacity(.55f * (1.f - static_cast<float>(i) / sweep_segments)));
        tip = tail;
    }
}

void weeds(Canvas& canvas, const Ecosystem& ecosystem, const ThemePalette& theme, FontFace face,
           bool glow, bool front, const BoardProfile& profile, Drift drift)
{
    constexpr int filtered_root_segments = 2;
    const int height = Canvas::line_height(face);
    const unsigned alpha = (front ? 242 : 255) * (ecosystem.night() ? 55 : 100) / 100;
    const auto plants = ecosystem.weeds();
    for (size_t index = 0; index < plants.size(); ++index) {
        const Seaweed& weed = plants[index];
        if (weed.front != front) {
            continue;
        }
        const bool distant = profile.render.tint_distant_weeds && !front && (index == 1 || index == 5 || index == 7);
        const unsigned weed_alpha = distant ? alpha * 65 / 100 : alpha;
        const auto tint = [&](uint16_t color) { return distant ? mix565(color, TT_RGB565(28, 95, 138), 89) : color; };
        const uint16_t stem_color = tint(theme.seaweed_base);
        const uint16_t tip_color = tint(theme.seaweed_tip);
        const int segments = std::max(1, round_pixel(weed.height / (height * .73f)));
        const bool tip_flip = static_cast<int>(ecosystem.elapsed() * 1.4 + weed.phase) % 2 != 0;
        for (int i = 0; i < segments; ++i) {
            const float along = segments == 1 ? .5f : static_cast<float>(i) / (segments - 1);
            auto position = ecosystem.weed_point(weed, along);
            PixelFraction fraction = drift.fraction;
            if (i >= filtered_root_segments) {
                position.x += fraction.x / 256.f;
                position.y += fraction.y / 256.f;
                fraction = {};
            }
            const Pixels point = pixel(position);
            const auto color = mix565(stem_color, tip_color, opacity(along));
            const bool flipped = i == segments - 1 ? tip_flip : i % 2 != 0;
            const float root = profile.hardware.is_amoled ? std::max(0.f, 1.f - 4.f * along) : 0.f;
            const unsigned segment_alpha = round_pixel(weed_alpha * (1.f - .35f * root));
            canvas.centered(point.x + drift.origin.x, point.y + drift.origin.y - height / 2,
                            flipped ? ")" : "(", face, color, segment_alpha, glow, fraction);
        }
    }
}

void draw_fish(Canvas& canvas, const Ecosystem& ecosystem, const Fish& fish, const ThemePalette& theme,
               FontFace face, bool glow, bool night, Pixels shift, float fade = 1.0f)
{
    const auto& species = TT_SPECIES[fish.species];
    const bool neon_evo = fish.stage() == STAGE_NEON_EVO;
    const bool garden_eel = fish.species == SPECIES_GARDEN_EEL;
    CreaturePose pose{
        .center = {fish.position.x, fish.position.y},
        .unit = static_cast<float>(Canvas::advance('o', face)),
        .size = fish.body_scale(),
        .pitch = fish.species == SPECIES_CRAB ? 0.f : fish.pitch,
        .squeeze = fish.turn_width(),
        .beat = fish.swim_phase(),
        .time = fish.clock(),
        .pulse = fish.pulse(),
        .facing_right = fish.faces_right(),
        .special = fish.special_pose(),
        .seed = fish.art_seed(),
        .night = night,
        .neon_evo = neon_evo,
        .body_stage = fish.body_stage(),
    };
    if (fish.species == SPECIES_SEAHORSE) {
        pose.seahorse_peck_offset = fish.seahorse_peck_offset();
    }
    if (garden_eel) {
        pose.size = ecosystem.eel_scale();
        pose.center.x += shift.x;
        pose.center.y += shift.y - kGardenEelCenterAboveFloorPx * pose.size;
        pose.eel_extension = fish.eel_extension();
        pose.eel_lean = fish.eel_lean();
        const auto layout = garden_eel_layout(pose.body_stage);
        for (unsigned i = 0; i < layout.count; ++i) {
            const float dx = layout.offset(i) * pose.size;
            pose.eel_floor_offsets[i] = ecosystem.floor_at(fish.position.x + dx) - fish.position.y;
        }
    }
    const unsigned flash = opacity(fish.knock_flash() * 0.75f);
    const auto lit = [&](uint16_t color) { return flash == 0 ? color : mix565(color, 0xffffu, flash); };
    const auto brighten = [&](uint16_t color) { return neon_evo ? mix565(color, 0xffffu, 56) : color; };
    const CreatureColors colors{
        .body = lit(brighten(theme.slots[species.color_slot])),
        .accent = lit(brighten(theme.slots[species.accent_slot])),
        .detail = theme.hud_text,
        .eye = neon_evo ? theme.slots[COLOR_SLOT_GOLD] : theme.hud_text,
        .alpha = opacity(fish.glow(night) * fade),
        .sand = theme.sand_color,
    };
    draw_creature(canvas, fish.species, pose, colors, face, glow);
}

void particles(Canvas& canvas, const Ecosystem& ecosystem, const ThemePalette& theme,
               float scale, bool prism, bool glow)
{
    constexpr float food_radii[] = {1.8f, 2.4f, 2.9f};
    constexpr auto particle_face = FontFace::EcoSmall;
    for (const Particle& particle : ecosystem.particles()) {
        const auto color = particle_color(particle, theme);
        const bool bubble = particle.kind == ParticleKind::Bubble;
        const bool trail = particle.kind == ParticleKind::Trail;
        const float twinkle = trail ? 0.55f + 0.45f * std::abs(std::sin(9.0f * particle.age + particle.twinkle_phase())) : 1.0f;
        const unsigned alpha = bubble ? (prism ? 217u : 140u) : opacity(particle.opacity() * twinkle);
        if (particle.kind == ParticleKind::Food) {
            canvas.dot({particle.position.x, particle.position.y}, food_radii[particle.variant] * scale,
                       color, alpha, glow);
            continue;
        }
        if (particle.kind == ParticleKind::Splash) {
            canvas.dot({particle.position.x, particle.position.y}, 1.3f * scale, color, alpha);
            continue;
        }
        const bool highlight = glow && (trail || particle.kind == ParticleKind::Feedback);
        const auto p = pixel(particle.position);
        canvas.centered(p.x, p.y - Canvas::line_height(particle_face) / 2, particle.glyph,
                        particle_face, color, alpha, highlight);
    }
    constexpr Point semicircle[]{
        {1.f, 0.f}, {.965926f, .258819f}, {.866025f, .5f}, {.707107f, .707107f},
        {.5f, .866025f}, {.258819f, .965926f}, {0.f, 1.f}, {-.258819f, .965926f},
        {-.5f, .866025f}, {-.707107f, .707107f}, {-.866025f, .5f}, {-.965926f, .258819f}, {-1.f, 0.f},
    };
    const uint16_t ripple_color = theme.slots[COLOR_SLOT_PRIMARY];
    for (const Ripple& ripple : ecosystem.ripples()) {
        for (int ring = 0; ring < Ripple::ring_count; ++ring) {
            const float age = ripple.age - Ripple::ring_interval * ring;
            if (age < 0.f || age >= Ripple::ring_seconds) {
                continue;
            }
            const float progress = age / Ripple::ring_seconds;
            const float radius = std::lerp(12.f, 108.f, progress) * scale;
            const unsigned alpha = opacity(.85f * (1.f - progress));
            for (float side : {-1.f, 1.f}) {
                Point points[std::size(semicircle)];
                for (size_t i = 0; i < std::size(points); ++i) {
                    points[i] = {ripple.position.x + semicircle[i].x * radius,
                                 ripple.position.y + semicircle[i].y * radius * side};
                }
                canvas.polyline(points, std::size(points), 1.6f * scale, ripple_color, alpha);
            }
        }
    }
}

void slash(Canvas& canvas, const AquariumInteraction& interaction, uint16_t color, bool glow)
{
    for (const auto& segment : interaction.slash_trail) {
        const unsigned alpha = opacity(1.f - static_cast<float>(interaction.time - segment.time) / kSlashLifeUs);
        if (alpha == 0) {
            continue;
        }
        const Pixels from = pixel(segment.from);
        const Pixels to = pixel(segment.to);
        if (glow) {
            const bool horizontal = std::abs(to.x - from.x) >= std::abs(to.y - from.y);
            const int dx = horizontal ? 0 : 1;
            const int dy = horizontal ? 1 : 0;
            canvas.line({from.x - dx, from.y - dy}, {to.x - dx, to.y - dy}, color, alpha / 4);
            canvas.line({from.x + dx, from.y + dy}, {to.x + dx, to.y + dy}, color, alpha / 4);
        }
        canvas.line(from, to, color, alpha);
    }
}

void prism_notice(Canvas& canvas, const BoardProfile& profile, int w, int h, const ThemePalette& theme,
                  bool prism, float remaining_seconds, Translation tr)
{
    const std::string_view message = prism ? tr("棱镜模式 · 再长按 1 秒退出", "Prism · Hold 1s to exit")
                                           : tr("已退出棱镜模式", "Prism off");
    const auto face = profile.ui.compact ? FontFace::UiSmall : FontFace::UiLarge;
    const Pixels size = Canvas::measure(message, face);
    const int padding_x = profile.ui.compact ? 12 : 20;
    const int padding_y = profile.ui.compact ? 6 : 10;
    const PixelRect box{(w - size.x) / 2 - padding_x, (h - size.y) / 2 - padding_y,
                        size.x + 2 * padding_x, size.y + 2 * padding_y};
    const float fade = std::min(1.f, remaining_seconds / 0.4f);
    const uint16_t gold = theme.slots[COLOR_SLOT_GOLD];
    canvas.round_rect(box, box.h / 2, mix565(theme.menu_bg, gold, 54), opacity(fade * .92f));
    canvas.round_outline(box, box.h / 2, gold, opacity(fade));
    canvas.centered(w / 2, box.y + padding_y, message, face, gold, opacity(fade));
}

void hold_ring(Canvas& canvas, HoldProgress hold, uint16_t color)
{
    constexpr int steps = 48;
    constexpr int radius = 25;
    const int progress = round_pixel(hold.fraction * steps);
    const auto point = [position = hold.position](int step, int r) {
        const float angle = 2.f * pi * step / steps - pi / 2.f;
        return Pixels{position.x + round_pixel(std::cos(angle) * r),
                      position.y + round_pixel(std::sin(angle) * r)};
    };
    for (int i = 0; i < steps; ++i) {
        const bool filled = i < progress;
        canvas.line(point(i, radius), point(i + 1, radius), color, filled ? 255 : 78);
        if (filled) {
            canvas.line(point(i, radius - 1), point(i + 1, radius - 1), color);
        }
    }
}

void format_clock(char (&time)[8], const ClockDisplay& clock)
{
    const unsigned minute = clock.minutes % (24 * 60);
    std::snprintf(time, sizeof(time), "%02u:%02u", minute / 60, minute % 60);
}

unsigned unset_clock_alpha(const Ecosystem& ecosystem, ClockSyncState state)
{
    if (state != ClockSyncState::Syncing) {
        return 128;
    }
    const float breath = 0.5f + 0.5f * std::sin(static_cast<float>(ecosystem.elapsed() * (2.0 * pi / 2.4)));
    return opacity(0.38f + 0.24f * breath);
}

std::string_view unset_clock_status(ClockSyncState state, Translation tr)
{
    switch (state) {
    case ClockSyncState::Syncing: return tr("校时中", "Syncing...");
    case ClockSyncState::Failed: return tr("校时失败 · 点此调时", "Sync failed · Tap to set");
    case ClockSyncState::Idle: return tr("未校时 · 点此调时", "Tap to set the time");
    }
    return tr("未校时 · 点此调时", "Tap to set the time");
}

int clock_digits_y(const BoardProfile& profile, PixelRect viewport)
{
    const bool wide = profile.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool small_square = profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE;
    const bool round = profile.hardware.shape == SCREEN_SHAPE_ROUND;
    return viewport.y + (small_square ? 14 : wide ? 8 : round ? 69 : 55) * viewport.h / profile.ui.ref_height;
}

FontFace prism_clock_face(const BoardProfile& profile, PixelRect viewport)
{
    constexpr int side_margin = 8;
    const auto fits = [&](FontFace face) {
        const int width = Canvas::measure("00:00", face).x + 2 * side_margin;
        if (profile.hardware.shape != SCREEN_SHAPE_ROUND) {
            return width <= viewport.w;
        }
        const float radius = viewport.h * 0.5f;
        const int margin = profile.hardware.is_amoled ? clock_drift.radius : 0;
        const float dy = radius - static_cast<float>(clock_digits_y(profile, viewport) - viewport.y - margin);
        const float chord = dy < radius ? 2.0f * std::sqrt(radius * radius - dy * dy) : 0.0f;
        return static_cast<float>(width) <= chord;
    };
    if (!profile.ui.compact && fits(FontFace::ClockLarge)) {
        return FontFace::ClockLarge;
    }
    return fits(FontFace::ClockSmall) ? FontFace::ClockSmall : FontFace::EcoSmall;
}

struct PrismClockLayout {
    PixelRect band;
    PixelFraction fraction;
    FontFace face;
};

PrismClockLayout prism_clock_layout(const BoardProfile& profile, PixelRect viewport, const Ecosystem& ecosystem)
{
    const auto face = prism_clock_face(profile, viewport);
    const auto size = Canvas::measure("00:00", face);
    const auto shift = pixel_shift(ecosystem, profile, clock_drift);
    const int x = viewport.x + (viewport.w - size.x) / 2 + shift.origin.x;
    const int y = clock_digits_y(profile, viewport) + shift.origin.y;
    return {{x, y, size.x + (shift.fraction.x != 0), size.y + (shift.fraction.y != 0)}, shift.fraction, face};
}

void prism_clock(Canvas& canvas, const BoardProfile& profile, PixelRect viewport,
                 const ThemePalette& theme, const Ecosystem& ecosystem, const ClockDisplay& clock)
{
    if (!clock.known) {
        return;
    }
    const auto layout = prism_clock_layout(profile, viewport, ecosystem);
    char time[8];
    format_clock(time, clock);
    canvas.text({layout.band.x, layout.band.y}, time, layout.face, theme.clock_color, 240, false, layout.fraction);
}

void clock_overlay(Canvas& canvas, const BoardProfile& profile, int w, int h, const Ecosystem& ecosystem,
                   const ThemePalette& theme, const ClockDisplay& clock, Translation tr)
{
    const auto drift = pixel_shift(ecosystem, profile, clock_drift);
    const auto shift = drift.origin;
    const bool wide = profile.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool small_square = profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE;
    const bool round = profile.hardware.shape == SCREEN_SHAPE_ROUND;
    const int x = w / 2 + shift.x;
    const int digits_y = clock_digits_y(profile, {0, 0, w, h}) + shift.y;
    const int summary_y = (small_square ? 73 : wide ? 49 : round ? 138 : 124) * h / profile.ui.ref_height + shift.y;
    const auto face = wide || small_square ? FontFace::ClockSmall : FontFace::ClockLarge;
    const Pixels radius{(small_square ? 112 : wide ? 136 : round ? 150 : 180) * w / profile.ui.ref_width,
                        (small_square ? 54 : wide ? 50 : round ? 84 : 100) * h / profile.ui.ref_height};
    canvas.dim_ellipse({x, digits_y + Canvas::line_height(face) / 2}, radius, !profile.render.use_water_gradient && theme.bg_amoled == 0);
    if (!clock.known) {
        const unsigned alpha = unset_clock_alpha(ecosystem, clock.sync_state);
        canvas.centered(x, digits_y, "--:--", face, theme.clock_color, alpha, false, drift.fraction);
        const auto label_face = wide || small_square ? FontFace::UiSmall : FontFace::UiLarge;
        const unsigned label_alpha = clock.sync_state == ClockSyncState::Syncing ? alpha
                                   : clock.sync_state == ClockSyncState::Failed ? 150u : 135u;
        canvas.centered(x, summary_y, unset_clock_status(clock.sync_state, tr), label_face, theme.clock_color,
                        label_alpha, false, drift.fraction);
        return;
    }

    char time[8];
    format_clock(time, clock);
    canvas.centered(x, digits_y, time, face, theme.clock_color, 240, false, drift.fraction);

    constexpr double item_seconds = 6.0;
    constexpr double fade_seconds = 0.6;
    const double cycle = std::fmod(ecosystem.elapsed(), 3 * item_seconds);
    const int item = static_cast<int>(cycle / item_seconds);
    const double age = cycle - item * item_seconds;
    const float fade = static_cast<float>(std::min(age, item_seconds - age) / fade_seconds);
    const unsigned alpha = opacity(std::min(fade, 1.f) * .62f);
    char summary[40];
    switch (item) {
    case 0:
        std::snprintf(summary, sizeof(summary), tr("陪伴第 %u 天", "Day %u"), ecosystem.running_seconds() / 86400 + 1);
        break;
    case 1:
        std::snprintf(summary, sizeof(summary), tr("今日进食 %lu", "Meals today %lu"), static_cast<unsigned long>(ecosystem.today_feed_count()));
        break;
    default:
        unsigned unlocked = 0;
        for (const auto& species : TT_SPECIES) {
            unlocked += ecosystem.unlocked(species.id);
        }
        std::snprintf(summary, sizeof(summary), tr("图鉴 %u / %u", "Species %u / %u"), unlocked, static_cast<unsigned>(SPECIES_COUNT));
        break;
    }
    canvas.centered(x, summary_y, summary, FontFace::SceneSmall, theme.clock_color, alpha, false, drift.fraction);
}

void hud(Canvas& canvas, const BoardProfile& profile, int w, int h, const Ecosystem& ecosystem,
         const ThemePalette& theme, float hud_opacity, Pixels shift, bool clock_visible)
{
    const bool wide = profile.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool round = profile.hardware.shape == SCREEN_SHAPE_ROUND;
    const Pixels bar{56 * w / profile.ui.ref_width, wide ? 3 : 4};
    const int bottom_inset = (round ? 14 : wide ? 7 : 10) * h / profile.ui.ref_height;
    const int bar_y = h - bottom_inset - bar.y + 2 * shift.y;
    canvas.round_rect({(w - bar.x) / 2 + shift.x, bar_y, bar.x, bar.y}, bar.y / 2, theme.hud_text, 64);
    if (hud_opacity <= 0.f) {
        return;
    }

    char capacity[16];
    ecosystem.format_fish_capacity(capacity, sizeof(capacity));
    char counts[44];
    std::snprintf(counts, sizeof(counts), "o %lu · %s", static_cast<unsigned long>(ecosystem.points()), capacity);
    const auto face = FontFace::SceneSmall;
    const auto size = Canvas::measure(counts, face);
    const int capsule_height = size.y + 8;
    const bool bottom = wide || (clock_visible && profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE);
    const int y = bottom ? bar_y - capsule_height - 4 * h / profile.ui.ref_height
                       : (round ? 12 : 8) * h / profile.ui.ref_height;
    const PixelRect capsule{(w - size.x) / 2 - 12, y, size.x + 24, capsule_height};
    canvas.round_rect(capsule, capsule.h / 2, theme.menu_bg, opacity(hud_opacity * .84f));
    canvas.round_outline(capsule, capsule.h / 2, theme.hud_muted, opacity(hud_opacity * .65f));
    canvas.centered(w / 2, y + 4, counts, face, theme.hud_text, opacity(hud_opacity));
}

}

PixelRect aquarium_viewport(const BoardProfile& profile, int w, int h, const Settings& settings)
{
    if (!settings.prism_enabled) {
        return {0, 0, w, h};
    }
    const int size_x = (profile.scene.prism_square_crop ? std::min(w, h) : w) * settings.prism_viewport_scale / 100;
    const int size_y = (profile.scene.prism_square_crop ? std::min(w, h) : h) * settings.prism_viewport_scale / 100;
    return {(w - size_x) / 2, (h - size_y) / 2, size_x, size_y};
}

PixelRect prism_clock_band(const BoardProfile& profile, PixelRect viewport, const Ecosystem& ecosystem)
{
    return prism_clock_layout(profile, viewport, ecosystem).band;
}

PixelRect aquarium_menu_hotzone(const BoardProfile& profile, int w, int h)
{
    const int width = profile.ui.menu_hot_width_px * w / profile.ui.ref_width;
    const int height = profile.ui.menu_hot_height_px * h / profile.ui.ref_height;
    return {(w - width) / 2, h - height, width, height};
}

PixelRect aquarium_clock_hotzone(const BoardProfile& profile, int w, int h)
{
    const bool wide = profile.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool small_square = profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE;
    const bool round = profile.hardware.shape == SCREEN_SHAPE_ROUND;
    const int width = (small_square ? 192 : wide ? 200 : round ? 276 : 280) * w / profile.ui.ref_width;
    const int y = (small_square ? 12 : wide ? 0 : round ? 54 : 40) * h / profile.ui.ref_height;
    const int height = (small_square ? 84 : wide ? 72 : 122) * h / profile.ui.ref_height;
    return {(w - width) / 2, y, width, height};
}

Pixels aquarium_cell(const BoardProfile& profile, int w, int h)
{
    return {std::max(5, (profile.scene.char_w * w + profile.ui.ref_width / 2) / profile.ui.ref_width),
            std::max(8, (profile.scene.char_h * h + profile.ui.ref_height / 2) / profile.ui.ref_height)};
}

void draw_aquarium(Canvas& canvas, const BoardProfile& profile, const Features& features, int w, int h,
                   const Ecosystem& ecosystem, const Settings& settings,
                   const AquariumInteraction& interaction, const std::optional<ClockDisplay>& clock)
{
    const ThemePalette& theme = TT_THEMES[settings.theme];
    const bool prism = settings.prism_enabled;
    const bool glow = profile.hardware.is_amoled || prism;
    const bool night = ecosystem.night();
    const auto face = profile.scene.char_w < 12 ? FontFace::EcoSmall : FontFace::EcoLarge;
    const DriftPattern scenery{profile.render.pixel_shift_max_px, weed_drift.vertical_step_sec};
    const auto shift = pixel_shift(ecosystem, profile, scenery).nearest();
    const auto plant_drift = pixel_shift(ecosystem, profile, weed_drift);

    background(canvas, profile, w, h, theme, prism);
    const auto viewport = aquarium_viewport(profile, w, h, settings);
    const bool round = profile.hardware.shape == SCREEN_SHAPE_ROUND;
    canvas.viewport(viewport, prism && settings.prism_mirror_h, prism && settings.prism_mirror_v);
    if (!prism && !night) {
        auto waterline = viewport;
        waterline.y += shift.y;
        surface(canvas, waterline, round, profile.render.use_water_gradient, profile.render.use_surface_caustics,
                theme, ecosystem.daypart(), ecosystem.elapsed());
    } else if (night && (round || profile.scene.has_wide_aquascape)) {
        plankton(canvas, ecosystem, round, theme.bubble_color);
    }
    sand(canvas, ecosystem, profile, theme, shift, face, prism);
    weeds(canvas, ecosystem, theme, face, glow, false, profile, plant_drift);
    for (const auto& fish : ecosystem.fish()) {
        draw_fish(canvas, ecosystem, fish, theme, face, glow, night, shift);
    }
    for (const auto& fish : ecosystem.departing()) {
        draw_fish(canvas, ecosystem, fish, theme, face, glow, night, shift);
    }
    if (const auto* fish = ecosystem.cameo()) {
        draw_fish(canvas, ecosystem, *fish, theme, face, glow, night, shift, ecosystem.cameo_opacity());
    }
    weeds(canvas, ecosystem, theme, face, glow, true, profile, plant_drift);
    particles(canvas, ecosystem, theme, profile.scene.char_w / 12.f, prism, glow);
    if (prism && clock && !interaction.menu_open) {
        prism_clock(canvas, profile, viewport, theme, ecosystem, *clock);
    }
    slash(canvas, interaction, theme.slots[COLOR_SLOT_PRIMARY], glow);
    canvas.full_view();

    if (!prism) {
        if (features.sonar && settings.sonar_visible) {
            sonar(canvas, w, h, theme, ecosystem.elapsed(), shift);
        }
        if (!interaction.menu_open) {
            if (clock) {
                clock_overlay(canvas, profile, w, h, ecosystem, theme, *clock, {settings.language});
            }
            hud(canvas, profile, w, h, ecosystem, theme, interaction.hud_opacity, shift, static_cast<bool>(clock));
        }
    }
    if (interaction.hold) {
        hold_ring(canvas, *interaction.hold, theme.slots[COLOR_SLOT_PRIMARY]);
    }
    if (!interaction.menu_open && interaction.prism_notice_until > interaction.time) {
        const float remaining = static_cast<float>(interaction.prism_notice_until - interaction.time) * 1.e-6f;
        prism_notice(canvas, profile, w, h, theme, prism, remaining, {settings.language});
    }
    if (!interaction.menu_open && interaction.companion_error_until > interaction.time) {
        const float remaining = static_cast<float>(interaction.companion_error_until - interaction.time) * 1.e-6f;
        const unsigned alpha = opacity(std::min(1.0f, remaining) * (0.5f + 0.5f * std::sin(remaining * 14.0f)));
        const int radius = profile.hardware.shape == SCREEN_SHAPE_ROUND ? std::min(w, h) / 2 - 3 : 22;
        for (int offset = -1; offset <= 1; ++offset) {
            const int inset = 3 + offset;
            canvas.round_outline({inset, inset, w - 2 * inset, h - 2 * inset}, radius - offset, companion_coral, alpha);
        }
    }

}

}
