#include "creatures.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string_view>

namespace tt {
namespace {

constexpr float pi = std::numbers::pi_v<float>;
constexpr int kMaxPathPoints = 20;
constexpr int kMaxSmoothPoints = 64;
constexpr int kSmoothSubdivisions = 3;
constexpr int kMaxGlyphs = 12;
constexpr float kSegmentPixels = 5.0f;
constexpr float kSmallFaceBelow = 10.5f;
constexpr float kGlyphTracking = 0.82f;

float rough_length(float dx, float dy)
{
    const float a = std::abs(dx);
    const float b = std::abs(dy);
    return std::max(a, b) + 0.4f * std::min(a, b);
}

uint32_t mirrored(uint32_t codepoint)
{
    switch (codepoint) {
    case '<': return '>';
    case '>': return '<';
    case '(': return ')';
    case ')': return '(';
    case '[': return ']';
    case ']': return '[';
    case '{': return '}';
    case '}': return '{';
    case '/': return '\\';
    case '\\': return '/';
    default: return codepoint;
    }
}

auto rotate_about(Point pivot, float angle)
{
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    return [=](Point p) -> Point {
        const float dx = p.x - pivot.x;
        const float dy = p.y - pivot.y;
        return {pivot.x + dx * cosine - dy * sine, pivot.y + dx * sine + dy * cosine};
    };
}

struct TextStyle {
    float wave{};
    float phase{};
    float alpha_scale{1.0f};
    bool force_small{};
};

struct Pen {
    Canvas& canvas;
    const CreaturePose& pose;
    FontFace face;
    unsigned alpha;
    uint16_t eye;
    bool glow;
    float cosine;
    float sine;
    float scale;
    float width;
    Point origin;
    float zoom = 1.0f;

    Pen(Canvas& target, const CreaturePose& p, FontFace f, const CreatureColors& colors, bool g, Point offset)
        : canvas(target), pose(p), face(f), alpha(colors.alpha), eye(colors.eye), glow(g),
          cosine(std::cos(p.pitch)), sine(std::sin(p.pitch)), scale(p.unit * p.size),
          width(std::max(1.6f, p.unit * 0.2f * std::sqrt(p.size))), origin(offset)
    {
    }

    Point at(Point local) const
    {
        const float x = (local.x * zoom + origin.x) * scale * pose.squeeze;
        const float y = (local.y * zoom + origin.y) * scale;
        const float rx = x * cosine - y * sine;
        const float ry = x * sine + y * cosine;
        return {pose.center.x + (pose.facing_right ? rx : -rx), pose.center.y + ry};
    }

    void line(Point from, Point to, uint16_t color, float weight = 1.0f) const
    {
        canvas.stroke(at(from), at(to), width * weight, color, alpha, glow);
    }

    void screen_path(const Point* screen, int count, uint16_t color, float weight) const
    {
        for (int i = 0; i + 1 < count; i += kMaxPathPoints - 1) {
            canvas.polyline(screen + i, std::min(kMaxPathPoints, count - i), width * weight, color, alpha, glow);
        }
    }

    template <int Count>
    void path(const Point (&points)[Count], uint16_t color, float weight = 1.0f) const
    {
        Point screen[Count];
        for (int i = 0; i < Count; ++i) {
            screen[i] = at(points[i]);
        }
        screen_path(screen, Count, color, weight);
    }

    int steps_for(float span, int least, int most) const
    {
        return std::clamp(static_cast<int>(span * scale * zoom / kSegmentPixels), std::min(least, most),
                          std::min(most, kMaxPathPoints - 1));
    }

    void curve(Point from, Point control, Point to, uint16_t color, float weight = 1.0f, int most = 8) const
    {
        const float span = rough_length(control.x - from.x, control.y - from.y) +
                           rough_length(to.x - control.x, to.y - control.y);
        const int steps = steps_for(span, 2, most);
        const float step = 1.0f / static_cast<float>(steps);
        Point screen[kMaxPathPoints];
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) * step;
            const float u = 1.0f - t;
            screen[i] = at({u * u * from.x + 2 * u * t * control.x + t * t * to.x,
                            u * u * from.y + 2 * u * t * control.y + t * t * to.y});
        }
        canvas.polyline(screen, steps + 1, width * weight, color, alpha, glow);
    }

    void smooth(std::initializer_list<Point> controls, uint16_t color, float weight = 1.0f) const
    {
        const Point* p = controls.begin();
        const int n = static_cast<int>(controls.size());
        Point screen[kMaxSmoothPoints];
        int used = 0;
        for (int i = 0; i + 1 < n && used + kSmoothSubdivisions < kMaxSmoothPoints; ++i) {
            const Point p0 = p[std::max(i - 1, 0)];
            const Point p1 = p[i];
            const Point p2 = p[i + 1];
            const Point p3 = p[std::min(i + 2, n - 1)];
            for (int s = 0; s < kSmoothSubdivisions; ++s) {
                const float t = static_cast<float>(s) / kSmoothSubdivisions;
                const float t2 = t * t;
                const float t3 = t2 * t;
                const auto blend = [&](float a, float b, float c, float d) {
                    return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3);
                };
                screen[used++] = at({blend(p0.x, p1.x, p2.x, p3.x), blend(p0.y, p1.y, p2.y, p3.y)});
            }
        }
        screen[used++] = at(p[n - 1]);
        screen_path(screen, used, color, weight);
    }

    void ellipse(Point middle, float rx, float ry, uint16_t color, float weight = 1.0f, float start = 0.0f,
                 float sweep = 2.0f * pi, int most = 16) const
    {
        const int steps = steps_for(std::abs(sweep) * std::max(rx, ry), static_cast<int>(std::abs(sweep) * 1.6f) + 1, most);
        const float step = sweep / static_cast<float>(steps);
        const float step_cosine = std::cos(step);
        const float step_sine = std::sin(step);
        float cosine_angle = std::cos(start);
        float sine_angle = std::sin(start);
        Point screen[kMaxPathPoints];
        for (int i = 0; i <= steps; ++i) {
            screen[i] = at({middle.x + rx * cosine_angle, middle.y + ry * sine_angle});
            const float next_cosine = cosine_angle * step_cosine - sine_angle * step_sine;
            sine_angle = sine_angle * step_cosine + cosine_angle * step_sine;
            cosine_angle = next_cosine;
        }
        canvas.polyline(screen, steps + 1, width * weight, color, alpha, glow);
    }

    void spiral(Point middle, float outer, float inner, float start, float turns, uint16_t color, float weight = 1.0f) const
    {
        const int steps = std::clamp(static_cast<int>(turns * 16.0f), 4, kMaxSmoothPoints - 1);
        Point screen[kMaxSmoothPoints];
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float angle = start + t * turns * 2.0f * pi;
            const float radius = outer + (inner - outer) * t;
            screen[i] = at({middle.x + radius * std::cos(angle), middle.y + radius * std::sin(angle)});
        }
        screen_path(screen, steps + 1, color, weight);
    }

    void dot(Point local, float radius, uint16_t color) const
    {
        canvas.dot(at(local), std::max(1.0f, radius * scale * zoom), color, alpha, glow);
    }

    FontFace text_face() const
    {
        return face == FontFace::EcoLarge && scale < kSmallFaceBelow ? FontFace::EcoSmall : face;
    }

    void text(Point local, std::string_view value, uint16_t color, TextStyle style = {}) const
    {
        const FontFace chosen = style.force_small ? FontFace::EcoSmall : text_face();
        uint32_t glyphs[kMaxGlyphs];
        int advances[kMaxGlyphs];
        int count = 0;
        float total = 0.0f;
        while (!value.empty() && count < kMaxGlyphs) {
            glyphs[count] = Canvas::next_codepoint(value);
            advances[count] = Canvas::advance(glyphs[count], chosen);
            total += static_cast<float>(advances[count++]) * kGlyphTracking;
        }
        float tracking = kGlyphTracking;
        if (pose.max_text_width > 0.0f && count > 1) {
            const float edge_glyphs = (advances[0] + advances[count - 1]) * 0.5f;
            const float center_span = total / kGlyphTracking - edge_glyphs;
            tracking = std::clamp((pose.max_text_width - edge_glyphs) / center_span, 0.0f, kGlyphTracking);
            total *= tracking / kGlyphTracking;
        }
        const float per_pixel = 1.0f / (scale * zoom);
        const int half_height = Canvas::line_height(chosen) / 2;
        const unsigned glyph_alpha = static_cast<unsigned>(alpha * style.alpha_scale);
        float cursor = -0.5f * total;
        for (int i = 0; i < count; ++i) {
            const float spacing = static_cast<float>(advances[i]) * tracking;
            const float middle = cursor + 0.5f * spacing;
            cursor += spacing;
            float sway = 0.0f;
            if (style.wave != 0.0f && i + 1 < count) {
                const float tailness = 1.0f - static_cast<float>(i) / static_cast<float>(count - 1);
                sway = style.wave * tailness * std::sin(style.phase - static_cast<float>(i) * 0.9f);
            }
            const Point p = at({local.x + middle * per_pixel, local.y + sway});
            const uint32_t codepoint = pose.facing_right ? glyphs[i] : mirrored(glyphs[i]);
            const uint16_t ink = pose.neon_evo && codepoint == U'°' ? eye : color;

            canvas.glyph({static_cast<int>(std::lround(p.x)) - advances[i] / 2,
                          static_cast<int>(std::lround(p.y)) - half_height},
                         codepoint, chosen, ink, glyph_alpha, glow);
        }
    }
};

float wave(float time, float speed, float offset = 0.0f)
{
    return std::sin(time * speed + offset);
}

void silverfish(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    constexpr std::string_view bodies[]{"><\xC2\xB0>", "><(\xC2\xB0>", "><((\xC2\xB0>"};
    const std::string_view body = bodies[pose.body_stage];
    const auto reflection = static_cast<unsigned>((1.0f - pose.squeeze) * 0.6f * 255.0f);
    const uint16_t color = reflection == 0 ? c.body : mix565(c.body, TT_RGB565(255, 255, 255), reflection);
    pen.text({0.0f, 0.0f}, body, color, {.wave = 0.26f, .phase = pose.beat * 2.0f * pi});
}

void neon_tetra(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const bool adult = pose.body_stage == kAdultBodyStage;
    pen.text({0.0f, 0.0f}, adult ? "><(\xC2\xB0>" : "><\xC2\xB0>", c.detail,
             {.wave = 0.2f, .phase = pose.beat * 2.0f * pi, .alpha_scale = 0.70f});
    Pen stripe(pen);
    const float brightness = (pose.night ? 0.35f : 1.0f) * (0.9f + 0.1f * wave(pose.time, 2.4f));
    const float stripe_strength = pose.body_stage == kJuvenileBodyStage ? 0.8f : 1.0f;
    stripe.alpha = static_cast<unsigned>(pen.alpha * brightness * stripe_strength);
    if (adult) {
        stripe.curve({-1.1f, -0.2f}, {0.1f, -0.4f}, {1.2f, -0.22f}, c.body, 1.3f);
        pen.curve({-1.15f, 0.3f}, {-0.5f, 0.44f}, {0.2f, 0.3f}, c.accent, 1.3f);
    } else {
        stripe.curve({-0.6f, -0.2f}, {0.1f, -0.32f}, {0.8f, -0.22f}, c.body, 1.3f);
    }
}

void angelfish(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float sway = wave(pose.time, 1.7f) * 0.3f;
    pen.text({0.2f, 0.0f}, pose.body_stage == kAdultBodyStage ? "<|(\xC2\xB0>" : "<(\xC2\xB0>", c.body,
             {.wave = 0.12f, .phase = pose.beat * 2.0f * pi});
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        const Point tip{-1.7f + sway * s, 3.45f * s};
        pen.curve({-0.55f, 0.675f * s}, {-0.8f, 2.7f * s}, tip, c.body);
        pen.curve(tip, {-0.9f, 1.5f * s}, {1.0f, 0.675f * s}, c.body);
    }
    pen.curve({0.4f, 0.825f}, {0.2f, 2.25f}, {-0.3f - sway, 3.45f}, c.accent, 0.5f);
    Pen bars(pen);
    bars.alpha = pen.alpha * 70 / 100;
    for (const float x : {-0.25f, 0.75f}) {
        const float inset = std::abs(x) * 0.4f;
        bars.curve({x, -1.9f + inset}, {x - 0.1f, 0.0f}, {x - 0.3f, 1.9f - inset}, c.accent, 0.55f);
    }
    pen.curve({0.55f, 0.9f}, {0.3f, 3.2f}, {-0.5f - sway * 1.6f, 4.9f}, c.accent, 0.45f);
}

void manta(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float mid = wave(pose.time, 1.55f);
    const float tip = wave(pose.time, 1.55f, -0.75f);
    const float far = wave(pose.time, 1.55f, -0.35f);

    Pen far_fin(pen);
    far_fin.alpha = pen.alpha * 52 / 100;
    const Point far_tip{-0.48f + 0.20f * far, -2.02f - 0.38f * far};
    far_fin.smooth({{1.62f, -0.58f}, {1.08f, -1.06f - 0.16f * mid}, {0.32f, -1.62f - 0.26f * mid}, far_tip}, c.body, 0.82f);
    far_fin.smooth({far_tip, {-0.32f, -1.24f - 0.18f * far}, {-0.78f, -0.58f - 0.08f * mid}, {-1.42f, -0.14f}}, c.body, 0.78f);
    far_fin.alpha = pen.alpha * 68 / 100;
    far_fin.smooth({{1.62f, -0.58f}, {2.08f, -0.60f}, {2.36f, -0.50f}, {2.14f, -0.32f}}, c.body, 0.85f);

    pen.curve({2.14f, -0.32f}, {2.06f, 0.02f}, {2.12f, 0.36f}, c.body, 0.82f);
    pen.smooth({{2.12f, 0.36f}, {2.36f, 0.56f}, {2.04f, 0.66f}, {1.56f, 0.60f}}, c.body);
    const Point near_tip{-0.62f + 0.22f * tip, 2.25f - 0.50f * tip};
    pen.smooth({{1.56f, 0.60f}, {1.02f, 1.18f - 0.22f * mid}, {0.20f, 1.82f - 0.38f * tip}, near_tip}, c.body, 1.08f);
    pen.smooth({near_tip, {-0.42f, 1.38f - 0.26f * tip}, {-0.82f, 0.65f - 0.10f * mid}, {-1.42f, 0.10f}}, c.body, 1.02f);

    Pen mark(pen);
    mark.alpha = pen.alpha * 45 / 100;
    mark.curve({1.22f, 0.40f}, {0.58f, 0.72f - 0.16f * mid}, {-0.08f, 0.48f - 0.10f * mid}, c.accent, 0.62f);
    mark.alpha = pen.alpha * 30 / 100;
    mark.smooth({{0.85f, 0.02f}, {0.05f, -0.05f * mid}, {-1.38f, -0.02f}}, c.accent, 0.5f);

    pen.text({1.72f, 0.70f}, "\xC2\xB0", c.detail, {.force_small = true});
    mark.alpha = pen.alpha * 42 / 100;
    mark.dot({1.78f, -0.44f}, 0.08f, c.detail);

    Point tail[8];
    for (int i = 0; i < 8; ++i) {
        const float along = i / 7.0f;
        tail[i] = {-1.42f - along * 2.55f, -0.02f + wave(pose.time, 2.2f, -along * 2.8f) * 0.26f * along};
    }
    pen.path(tail, c.accent, 0.72f);
    pen.text({tail[7].x - 0.24f, tail[7].y}, "\xC2\xB7", c.accent, {.force_small = true});
}

void crab(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const bool alarmed = pose.special;
    const float step = std::sin(pose.beat * 2.0f * pi);
    const float open = alarmed ? 1.0f : 0.45f + 0.45f * wave(pose.time, 2.3f);
    const float raise = alarmed ? 0.6f : 0.0f;
    pen.text({0.0f, 0.15f}, alarmed ? "(O_O)" : "(\xC2\xB0w\xC2\xB0)", c.body);
    for (int side = -1; side <= 1; side += 2) {
        const float s = static_cast<float>(side);
        const Point hand{2.6f * s, -1.95f - raise};
        pen.curve({2.0f * s, 0.0f}, {2.9f * s, -0.6f - raise * 0.5f}, hand, c.body);
        pen.line(hand, {(2.6f - 0.25f - 0.2f * open) * s, hand.y - 0.75f}, c.accent);
        pen.line(hand, {(2.6f + 0.25f + 0.2f * open) * s, hand.y - 0.75f}, c.accent);
        for (int leg = 0; leg < 3; ++leg) {
            const float x = (1.3f - 0.45f * static_cast<float>(leg)) * s;
            const float lift = (leg % 2 == 0 ? step : -step) * 0.18f;
            pen.line({x, 0.825f}, {x + 0.5f * s, 1.875f + lift}, c.body, 0.7f);
        }
    }
}

void jellyfish(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float pulse = pose.pulse;
    const float squeeze = 1.0f - 0.18f * pulse;
    const float rise = 0.2f * pulse;
    const float rx = 2.1f * squeeze;
    pen.ellipse({0.0f, 0.3f - rise}, rx, 2.55f + rise, c.body, 1.0f, pi, pi, 16);
    pen.curve({-rx, 0.3f - rise}, {0.0f, 1.125f - rise}, {rx, 0.3f - rise}, c.body, 0.8f);
    pen.text({0.0f, -0.45f - rise}, "^o^", c.detail);
    for (int i = 0; i < 4; ++i) {
        const float x = (-1.35f + 0.9f * static_cast<float>(i)) * squeeze;
        const float length = 3.075f * (1.0f + 0.12f * pulse);
        Point strand[7];
        for (int k = 0; k < 7; ++k) {
            const float along = static_cast<float>(k) / 6.0f;
            strand[k] = {x + 0.45f * along * (1.0f - 0.4f * pulse) *
                                 wave(pose.time, 2.6f, static_cast<float>(i) * 1.3f - along * 6.0f),
                         0.975f - rise + along * length};
        }
        pen.path(strand, i == 0 || i == 3 ? c.accent : c.body);
    }
}

[[gnu::noinline]] void turtle(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float swing = 0.35f * std::sin(pose.beat * 2.0f * pi);
    const auto far = rotate_about({0.5f, -0.2f}, -0.7f * swing);
    Pen far_fin(pen);
    far_fin.alpha = pen.alpha * 45 / 100;
    far_fin.curve(far({0.6f, -0.2f}), far({1.1f, 0.5f}), far({0.1f, 0.95f}), c.body, 0.8f);
    far_fin.curve(far({0.1f, 0.95f}), far({0.4f, 0.35f}), far({0.2f, -0.2f}), c.body, 0.8f);

    pen.curve({-2.3f, -0.05f}, {-0.4f, -3.35f}, {1.5f, -0.05f}, c.body);
    pen.text({-0.4f, -0.55f}, "###", c.accent);
    pen.curve({-2.3f, -0.05f}, {-0.4f, 0.4f}, {1.5f, -0.05f}, c.body, 0.7f);

    const float nod = 0.07f * wave(pose.time, 1.3f);
    pen.smooth({{1.4f, -0.4f}, {1.95f, -0.85f + nod}, {2.55f, -1.2f + nod}, {3.2f, -1.15f + nod},
                {3.55f, -0.8f + nod}, {3.35f, -0.42f + nod}, {2.6f, -0.32f + nod}, {1.5f, -0.05f}}, c.body);
    pen.text({2.95f, -0.45f + nod}, "\xC2\xB0", c.detail);

    const auto near = rotate_about({1.0f, -0.1f}, swing);
    pen.curve(near({1.05f, -0.1f}), near({2.0f, 0.75f}), near({0.55f, 1.55f}), c.body);
    pen.curve(near({0.55f, 1.55f}), near({0.95f, 0.65f}), near({0.45f, -0.05f}), c.body);
    const auto rear = rotate_about({-1.9f, -0.05f}, -0.5f * swing);
    pen.curve(rear({-1.7f, 0.0f}), rear({-2.2f, 0.7f}), rear({-2.8f, 0.75f}), c.body, 0.9f);
    pen.curve(rear({-2.8f, 0.75f}), rear({-2.3f, 0.3f}), rear({-2.15f, -0.05f}), c.body, 0.9f);
    pen.line({-2.3f, -0.3f}, {-2.8f, -0.15f}, c.body, 0.7f);
}

void puffer(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float phase = pose.beat * 2.0f * pi;
    if (pose.special) {
        const float breathe = 1.0f + 0.04f * wave(pose.time, 5.0f);
        const float r = 1.75f * breathe;
        pen.ellipse({0.0f, 0.0f}, r, r, c.body, 1.0f, 0.0f, 2.0f * pi, 18);
        for (int i = 0; i < 12; ++i) {
            const float angle = 2.0f * pi * static_cast<float>(i) / 12.0f + 0.13f;
            const Point root{std::cos(angle) * r, std::sin(angle) * r};
            pen.line(root, {root.x * 1.3f, root.y * 1.3f}, c.accent, 0.8f);
        }
        pen.text({0.1f, -0.1f}, "O_O", c.detail);
        pen.text({-2.55f, 0.15f * std::sin(phase)}, ">", c.body);
        return;
    }
    pen.ellipse({0.15f, 0.0f}, 1.5f, 1.15f, c.body, 1.0f, 0.0f, 2.0f * pi, 16);
    pen.text({-1.85f, 0.15f * std::sin(phase)}, ">", c.body);
    pen.text({0.85f, -0.3f}, "\xC2\xB0", c.detail);
    pen.curve({0.2f, 0.35f}, {-0.1f + 0.15f * std::sin(phase), 0.7f}, {-0.4f, 0.4f}, c.accent, 0.8f, 4);
    for (const Point spot : {Point{-0.55f, -0.45f}, Point{-0.05f, -0.7f}, Point{-0.7f, 0.25f}, Point{0.4f, -0.45f}}) {
        pen.dot(spot, 0.07f, c.accent);
    }
    pen.ellipse({1.68f, 0.2f}, 0.13f, 0.11f, c.accent, 0.7f, 0.0f, 2.0f * pi, 6);
}

void seahorse(Pen pen, const CreatureColors& c, const CreaturePose& pose)
{
    pen.zoom = kSeahorseZoom;
    const float peck = pose.seahorse_peck_offset / (pen.scale * pen.zoom);
    const auto reach = [peck](Point p) -> Point {
        return {p.x + peck * std::clamp(-p.y - 1.0f, 0.0f, 1.0f), p.y};
    };
    const float flutter = 0.18f * wave(pose.time, 9.0f);
    const float curl = 0.06f * wave(pose.time, 1.1f);
    pen.smooth({reach({kSeahorseSnoutX, kSeahorseSnoutY}), reach({1.6f, -2.45f}), reach({1.05f, -2.6f}), reach({0.75f, -3.0f}), reach({0.25f, -3.3f}), reach({-0.3f, -3.1f}), reach({-0.5f, -2.6f}),
                reach({-0.4f, -2.1f}), reach({-0.85f, -1.3f}), {-1.1f, -0.3f}, {-0.9f, 0.6f}, {-0.35f, 1.35f}, {0.05f, 2.05f}, {0.25f, 2.65f}}, c.body);
    pen.smooth({reach({2.3f, -1.68f}), reach({1.5f, -2.0f}), reach({1.05f, -2.0f}), reach({0.65f, -1.8f}), reach({0.35f, -1.5f}), {0.75f, -0.95f},
                {1.15f, -0.15f}, {0.9f, 0.6f}, {0.45f, 1.25f}, {0.5f, 1.75f}, {0.7f, 2.35f}}, c.body);
    pen.line(reach({kSeahorseSnoutX, kSeahorseSnoutY}), reach({2.3f, -1.68f}), c.body, 0.8f);
    pen.curve({0.25f, 2.65f}, {0.3f, 3.0f}, {0.0f, 3.25f}, c.body, 1.0f, 4);
    pen.smooth({{0.7f, 2.35f}, {0.85f, 2.95f}, {0.6f, 3.45f}, {0.0f, 3.65f}}, c.body);
    pen.spiral({-0.15f, 3.0f}, 0.65f, 0.12f, pi * (0.4f + curl), 1.25f, c.body);
    pen.text(reach({0.45f, -2.2f}), "\xC2\xB0", c.detail);
    for (const float x : {0.0f, 0.4f, -0.35f}) {
        pen.line(reach({x, -3.2f}), reach({x * 1.3f - 0.05f, -3.55f}), c.accent, 0.6f);
    }
    pen.smooth({{-0.95f, -1.0f}, {-1.75f + flutter, -0.85f}, {-1.95f + flutter, -0.35f}, {-1.8f + flutter, 0.05f}, {-1.05f, 0.15f}}, c.accent, 0.7f);
    for (int i = 0; i < 3; ++i) {
        const float y = static_cast<float>(i);
        pen.line({-1.05f, -0.7f + 0.35f * y}, {-1.85f + flutter * (i % 2 == 0 ? 1.0f : -1.0f), -0.75f + 0.4f * y}, c.accent, 0.45f);
    }
    constexpr struct { float y, back, front; } rings[]{
        {-0.75f, -0.98f, 0.92f}, {-0.25f, -1.06f, 1.1f}, {0.25f, -1.0f, 1.05f},
        {0.75f, -0.8f, 0.8f}, {1.25f, -0.38f, 0.48f},
    };
    for (const auto& ring : rings) {
        pen.text({(ring.back + ring.front) * 0.5f + 0.15f, ring.y}, "=", c.accent, {.force_small = true});
    }
}

[[gnu::noinline]] void garden_eel(Canvas& canvas, const CreaturePose& pose, const CreatureColors& colors, FontFace face, bool glow)
{
    const auto layout = garden_eel_layout(pose.body_stage);
    constexpr Point hole[]{{6.0f, 0.0f}, {5.2f, 1.1f}, {3.0f, 1.91f}, {0.0f, 2.2f}, {-3.0f, 1.91f},
                           {-5.2f, 1.1f}, {-6.0f, 0.0f}, {-5.2f, -1.1f}, {-3.0f, -1.91f}, {0.0f, -2.2f},
                           {3.0f, -1.91f}, {5.2f, -1.1f}, {6.0f, 0.0f}};
    const float scale = pose.size;
    const auto body_face = scale < 0.65f ? FontFace::EcoSmall : face;
    const auto draw_glyph = [&](Point point, uint32_t codepoint, FontFace font, uint16_t color, bool halo) {
        const Pixels start{static_cast<int>(std::lround(point.x)) - Canvas::advance(codepoint, font) / 2,
                           static_cast<int>(std::lround(point.y)) - Canvas::line_height(font) / 2};
        canvas.glyph(start, codepoint, font, color, colors.alpha, halo);
    };
    const auto gold = mix565(colors.body, colors.accent, 26);
    const auto coral = mix565(colors.body, colors.accent, 179);
    for (unsigned i = 0; i < layout.count; ++i) {
        const float x = pose.center.x + layout.offset(i) * scale;
        const float base = pose.center.y + (kGardenEelCenterAboveFloorPx - 2.0f) * scale + pose.eel_floor_offsets[i];
        Point ring[std::size(hole)];
        for (size_t j = 0; j < std::size(hole); ++j) {
            ring[j] = {x + hole[j].x * scale, base + hole[j].y * scale};
        }
        canvas.polyline(ring, std::size(ring), std::max(1.0f, 1.6f * scale),
                        colors.sand, colors.alpha * 9 / 10);
        const float length = layout.height(i) * pose.eel_extension * scale;
        if (length < 3.0f) {
            continue;
        }
        const float phase = pose.seed + static_cast<float>(i) * 1.7f;
        const float sway = pose.time * 1.3f + phase;
        const float head_room = face == FontFace::EcoSmall ? 7.0f * scale + Canvas::line_height(body_face) * 0.5f : 0.0f;
        const float spine_height = std::max(0.0f, length - head_room * pose.eel_extension);
        Point spine[11];
        for (size_t j = 0; j < std::size(spine); ++j) {
            const float along = static_cast<float>(j) / 10.0f;
            spine[j] = {x + std::sin(sway - along * 2.2f) * 6.0f * along * pose.eel_extension * scale +
                            pose.eel_lean[i] * along * along,
                        base - along * spine_height};
        }
        const int count = std::max(1, static_cast<int>(std::lround(length / 11.0f)));
        for (int j = 0; j < count; ++j) {
            const float along = (static_cast<float>(j) + 0.5f) / count;
            const auto point = spine[std::lround(along * 10.0f)];
            draw_glyph(point, j % 2 == 0 ? ')' : '(', body_face, j % 3 == 2 ? coral : gold, glow);
        }
        const Point head = spine[10];
        draw_glyph({head.x, head.y - 6.0f * scale}, 'o', body_face, colors.body, glow);
        if (std::sin(pose.time * 0.7f + phase * 3.0f) <= 0.97f) {
            draw_glyph({head.x + 3.0f * scale, head.y - 7.0f * scale}, U'·', FontFace::EcoSmall,
                       colors.detail, false);
        }
    }
}

[[gnu::noinline]] void angler(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    const float sway = kAnglerLureSway * wave(pose.time, kAnglerLureRate);
    Pen body(pen);
    body.alpha = pen.alpha * 75 / 100;
    body.smooth({{1.9f, -0.25f}, {1.35f, -1.1f}, {0.0f, -1.4f}, {-1.3f, -0.95f}, {-1.95f, -0.1f}}, c.body);
    body.smooth({{-1.95f, -0.1f}, {-1.2f, 0.9f}, {0.2f, 1.2f}, {1.5f, 0.8f}, {2.15f, 0.3f}}, c.body);
    pen.text({0.95f, -0.45f}, "\xC2\xB0", c.detail);
    Pen jaw(pen);
    jaw.alpha = pen.alpha * 70 / 100;
    jaw.curve({2.12f, 0.1f}, {1.8f, 0.34f}, {1.3f, 0.26f}, c.detail, 0.5f);
    jaw.alpha = pen.alpha * 55 / 100;
    jaw.line({1.86f, 0.2f}, {1.83f, 0.02f}, c.detail, 0.45f);
    body.text({-2.55f, -0.05f}, "><", c.body);
    Pen rod(pen);
    rod.alpha = pen.alpha * 70 / 100;
    rod.curve({0.75f, -1.35f}, {1.7f, -2.9f + sway}, {2.85f, -2.05f + sway}, c.accent, 0.55f);
    const Point lure{kAnglerLureX, kAnglerLureY + sway};
    const float pulse = 0.6f + 0.4f * wave(pose.time, 2.6f);
    Pen light(pen);
    light.alpha = static_cast<unsigned>(pen.alpha * 0.10f * pulse);
    light.dot(lure, 0.95f, c.accent);
    light.alpha = static_cast<unsigned>(pen.alpha * 0.24f * pulse);
    light.dot(lure, 0.55f, c.accent);
    light.alpha = static_cast<unsigned>(pen.alpha * (0.7f + 0.3f * pulse));
    light.dot(lure, 0.20f, c.accent);
}

void submarine(const Pen& pen, const CreatureColors& c, const CreaturePose& pose)
{
    pen.text({0.0f, 0.525f}, "=[o o o]>", c.body);
    const Point tower[]{{-0.4f, -0.225f}, {-0.4f, -1.35f}, {0.9f, -1.35f}, {0.9f, -0.225f}};
    const Point periscope[]{{0.25f, -1.35f}, {0.25f, -2.4f}, {0.75f, -2.4f}};
    pen.path(tower, c.body);
    pen.path(periscope, c.detail, 0.7f);
    const bool spin = static_cast<int>(pose.time * 8.0f) % 2 == 0;
    pen.text({-4.2f, 0.525f}, spin ? "\xC3\x97" : "+", c.accent);
}

}

Point specimen_half_extent(SpeciesId species, float unit)
{
    const auto& definition = TT_SPECIES[species];
    const float scale = species == SPECIES_GARDEN_EEL ? garden_eel_scale(unit) : unit * definition.adult_scale;
    return {definition.art_half_width * scale, definition.art_half_height * scale};
}

void draw_creature(Canvas& canvas, SpeciesId species, const CreaturePose& pose, const CreatureColors& colors,
                   FontFace face, bool glow)
{
    constexpr Point offsets[SPECIES_COUNT]{
        {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, -0.3f}, {0.92f, -0.175f}, {0.0f, 0.62f},
        {0.0f, -0.83f}, {-0.34f, 0.0f}, {0.21f, 0.0f}, {kSeahorseArtOffsetX, kSeahorseArtOffsetY}, {0.46f, 0.67f},
        {0.0f, 0.0f}, {0.0f, kAnglerArtOffsetY},
    };
    const Pen pen(canvas, pose, face, colors, glow, offsets[species]);
    switch (species) {
    case SPECIES_SILVERFISH: silverfish(pen, colors, pose); break;
    case SPECIES_NEON_TETRA: neon_tetra(pen, colors, pose); break;
    case SPECIES_ANGELFISH: angelfish(pen, colors, pose); break;
    case SPECIES_MANTA_RAY: manta(pen, colors, pose); break;
    case SPECIES_CRAB: crab(pen, colors, pose); break;
    case SPECIES_JELLYFISH: jellyfish(pen, colors, pose); break;
    case SPECIES_TURTLE: turtle(pen, colors, pose); break;
    case SPECIES_PUFFER: puffer(pen, colors, pose); break;
    case SPECIES_SEAHORSE: seahorse(pen, colors, pose); break;
    case SPECIES_SUBMARINE: submarine(pen, colors, pose); break;
    case SPECIES_GARDEN_EEL: garden_eel(canvas, pose, colors, face, glow); break;
    case SPECIES_ANGLER: angler(pen, colors, pose); break;
    case SPECIES_COUNT: break;
    }
}


void draw_specimen(Canvas& canvas, PixelRect area, SpeciesId species, const CreatureColors& colors, FontFace face,
                   float time, bool glow)
{
    const float unit = static_cast<float>(Canvas::advance('o', face));
    const Point extent = specimen_half_extent(species, unit);
    const float adult_scale = species == SPECIES_GARDEN_EEL ? garden_eel_scale(unit) : TT_SPECIES[species].adult_scale;
    constexpr float artwork_fraction = 0.84f;
    const float height = area.h * artwork_fraction -
                         (species == SPECIES_GARDEN_EEL ? Canvas::line_height(FontFace::EcoSmall) : 0);
    const float fit = std::min({1.0f, area.w * artwork_fraction / (2.0f * extent.x), height / (2.0f * extent.y)});
    const CreaturePose pose{
        .center = {static_cast<float>(area.x + area.w / 2), static_cast<float>(area.y + area.h / 2)},
        .unit = unit,
        .size = fit * adult_scale,
        .beat = time * 0.7f,
        .time = time,
        .pulse = 0.3f + 0.2f * std::sin(time * 2.5f),
        .max_text_width = area.w * artwork_fraction,
    };
    draw_creature(canvas, species, pose, colors, face, glow);
}

}
