#include "canvas_rgb565.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "glyphs.h"

#if defined(ESP_PLATFORM) && defined(TT_FAST_POLYLINE)
#include "esp_attr.h"
#endif

namespace tt {
namespace {

constexpr int tiles_per_row = 32;
constexpr int mono_ascii_first = 32;
constexpr int mono_ascii_end = 127;
constexpr int mono_width_large = 12;
constexpr int mono_height_large = 18;
constexpr int mono_width_small = 9;
constexpr int mono_height_small = 13;
constexpr int scene_small_cell = 16;
constexpr int halo_padding = 1;
constexpr int kVignetteHalfWidth = 45;
constexpr int kVignetteHalfHeight = 25;
constexpr int kVignetteLevels = 4;
constexpr auto kVignetteWidths = [] {
    std::array<std::array<uint8_t, kVignetteLevels>, kVignetteHalfHeight> rows{};
    for (int y = 0; y < kVignetteHalfHeight; ++y) {
        for (int tier = 0; tier < kVignetteLevels; ++tier) {
            const int radius = (kVignetteLevels - tier) * kVignetteHalfWidth * kVignetteHalfHeight;
            const int dy = y * kVignetteHalfWidth * kVignetteLevels;
            for (int x = 1; x <= kVignetteHalfWidth; ++x) {
                const int dx = x * kVignetteHalfHeight * kVignetteLevels;
                if (dx * dx + dy * dy > radius * radius) {
                    break;
                }
                rows[y][tier] = x;
            }
        }
    }
    return rows;
}();
constexpr float kGlowSpread = 1.6f;
constexpr float kGlowSpreadPerRadius = 1.25f;
constexpr float kGlowStrength = 0.22f;
constexpr uint8_t coverage_2bit[] = {0, 85, 170, 255};
constexpr uint8_t coverage_mono[] = {0, 0, 18, 36, 55, 73, 91, 109, 128, 146, 164, 182, 200, 219, 237, 255};
constexpr uint8_t coverage_glow[] = {0, 48, 18, 36, 55, 73, 91, 109, 128, 146, 164, 182, 200, 219, 237, 255};

uint32_t tile_mask(int first, int last)
{
    return (UINT32_MAX << first) & (UINT32_MAX >> (tiles_per_row - 1 - last));
}

constexpr bool uses_large_ui_atlas(FontFace face)
{
    return face != FontFace::UiSmall && face != FontFace::UiCompact;
}

int ui_scale(FontFace face)
{
    switch (face) {
    case FontFace::UiSmall:
    case FontFace::UiLarge: return uses_large_ui_atlas(face) ? 2 : 1;
    case FontFace::UiCompact: return 1;
    case FontFace::UiLarge3x: return uses_large_ui_atlas(face) ? 3 : 1;
    default: return 0;
    }
}

bool is_clock_face(FontFace face)
{
    return face == FontFace::ClockLarge || face == FontFace::ClockSmall;
}

template<size_t Size>
int narrow_index(uint32_t codepoint, const uint32_t (&symbols)[Size])
{
    if (codepoint >= mono_ascii_first && codepoint < mono_ascii_end) {
        return static_cast<int>(codepoint) - mono_ascii_first;
    }
    for (size_t i = 0; i < Size; ++i) {
        if (codepoint == symbols[i]) {
            return mono_ascii_end - mono_ascii_first + static_cast<int>(i);
        }
    }
    return -1;
}

int round_inset(int row, int radius)
{
    if (row >= radius) {
        return 0;
    }
    const int diameter = 2 * radius;
    const int dy = diameter - 2 * row - 1;
    const int limit = diameter * diameter - dy * dy;
    int dx = diameter - 1;
    while (dx * dx > limit) {
        dx -= 2;
    }
    return (diameter - 1 - dx) / 2;
}

float fast_sqrt(float value)
{
    const float half = value * 0.5f;
    float estimate = std::bit_cast<float>(0x5f3759dfu - (std::bit_cast<uint32_t>(value) >> 1));
    estimate *= 1.5f - half * estimate * estimate;
    estimate *= 1.5f - half * estimate * estimate;
    return value * estimate;
}

uint16_t blend(uint16_t destination, uint16_t color, unsigned alpha)
{
    return alpha == 255 ? color : mix565(destination, color, alpha);
}

int fast_floor(float value)
{
    constexpr int bias = 1 << 14;
    return static_cast<int>(value + static_cast<float>(bias)) - bias;
}

uint32_t spread565(uint16_t color)
{
    return (color | (static_cast<uint32_t>(color) << 16)) & 0x07E0F81Fu;
}

uint16_t mix565_32(uint16_t destination, uint32_t spread_color, unsigned amount)
{
    const uint32_t background = spread565(destination);
    const uint32_t mixed = ((((spread_color - background) * amount) >> 5) + background) & 0x07E0F81Fu;
    return static_cast<uint16_t>(mixed | (mixed >> 16));
}

constexpr unsigned read_row_mask(const uint8_t*& data, int stride)
{
    unsigned mask = *data++;
    if (stride > 8) {
        mask |= static_cast<unsigned>(*data++) << 8;
    }
    return mask;
}

struct GlyphInk {
    uint8_t left;
    uint8_t top;
    uint8_t width;
    uint8_t height;

    operator PixelRect() const { return {left, top, width, height}; }
};

template<int Bits>
constexpr GlyphInk glyph_ink(const uint8_t* data, int width, int height)
{
    constexpr int pixels_per_byte = 8 / Bits;
    const int stride = (width + pixels_per_byte - 1) / pixels_per_byte;
    int left = width;
    int right = 0;
    int top = height;
    int bottom = 0;
    for (int y = 0; y < height; ++y) {
        const auto mask = read_row_mask(data, stride);
        if (mask) {
            left = std::min(left, std::countr_zero(mask) * pixels_per_byte);
            right = std::max(right, std::min(width, (32 - std::countl_zero(mask)) * pixels_per_byte));
            top = std::min(top, y);
            bottom = y + 1;
            data += std::popcount(mask);
        }
    }
    return {static_cast<uint8_t>(left), static_cast<uint8_t>(top), static_cast<uint8_t>(std::max(0, right - left)),
            static_cast<uint8_t>(std::max(0, bottom - top))};
}

template<int Bits, size_t N>
constexpr auto atlas_ink(const uint8_t* data, const uint16_t (&offsets)[N], int width, int height)
{
    std::array<GlyphInk, N> bounds{};
    for (size_t i = 0; i < N; ++i) {
        bounds[i] = glyph_ink<Bits>(data + offsets[i], width, height);
    }
    return bounds;
}

constexpr auto mono_large_ink = atlas_ink<4>(mono_large, mono_large_offsets, mono_width_large + 2 * halo_padding,
                                         mono_height_large + 2 * halo_padding);
constexpr auto mono_small_ink = atlas_ink<4>(mono_small, mono_small_offsets, mono_width_small + 2 * halo_padding,
                                         mono_height_small + 2 * halo_padding);
constexpr auto clock_large_ink = atlas_ink<2>(clock_large_digits, clock_large_digits_offsets, clock_large_digit_width,
                                          clock_large_height);
constexpr auto clock_small_ink = atlas_ink<2>(clock_small_digits, clock_small_digits_offsets, clock_small_digit_width,
                                          clock_small_height);
constexpr auto clock_large_colon_ink = glyph_ink<2>(clock_large_colon, clock_large_colon_width, clock_large_height);
constexpr auto clock_small_colon_ink = glyph_ink<2>(clock_small_colon, clock_small_colon_width, clock_small_height);

}

bool PixelRect::contains(int px, int py) const
{
    return px >= x && py >= y && px < x + w && py < y + h;
}

uint16_t mix565(uint16_t from, uint16_t to, unsigned amount)
{
    const unsigned inverse = 255 - amount;
    const unsigned red = ((from >> 11) * inverse + (to >> 11) * amount + 127) / 255;
    const unsigned green = (((from >> 5) & 63) * inverse + ((to >> 5) & 63) * amount + 127) / 255;
    const unsigned blue = ((from & 31) * inverse + (to & 31) * amount + 127) / 255;
    return static_cast<uint16_t>((red << 11) | (green << 5) | blue);
}

Canvas::Canvas(uint16_t* pixels, int width, int height)
    : Canvas(pixels, width, height, std::nothrow)
{
    if (!ready()) {
        std::abort();
    }
}

Canvas::Canvas(uint16_t* pixels, int width, int height, std::nothrow_t)
    : pixels_(pixels), width_(width), height_(height), tile_width_(width <= 512 ? 16 : 32),
      tile_rows_(height > 0 ? (height - 1) / tile_height + 1 : 0)
{
    const auto rows = static_cast<size_t>(tile_rows_);
    if (width <= 0 || height <= 0 || rows > PTRDIFF_MAX / sizeof(uint32_t)) {
        return;
    }
    if (width <= tile_width_ * tiles_per_row) {
        dirty_rows_.reset(new (std::nothrow) uint32_t[rows]{});
        damage_rows_.reset(new (std::nothrow) uint32_t[rows]{});
    }
    coverage_row_.reset(new (std::nothrow) uint8_t[static_cast<size_t>(width)]{});
    full_view();
}

bool Canvas::ready() const
{
    return coverage_row_ && (width_ > tile_width_ * tiles_per_row || (dirty_rows_ && damage_rows_));
}

void Canvas::damage_after(const Canvas& previous, bool compare_pixels)
{
    whole_frame_damage_ = whole_frame_dirty_ || previous.whole_frame_dirty_ ||
                          width_ != previous.width_ || height_ != previous.height_ ||
                          !dirty_rows_ || !previous.dirty_rows_;
    if (whole_frame_damage_) {
        return;
    }
    for (int row = 0; row < tile_rows_; ++row) {
        const uint32_t drawn = dirty_rows_[row] | previous.dirty_rows_[row];
        uint32_t matching = compare_pixels ? dirty_rows_[row] & previous.dirty_rows_[row] : 0;
        const uint32_t pairs = matching & (matching >> 1) & 0x55555555u;
        const int bottom = std::min(height_, (row + 1) * tile_height);
        for (int y = row * tile_height; y < bottom && matching != 0; ++y) {
            const auto* next = pixels_ + y * width_;
            const auto* shown = previous.pixels_ + y * width_;
            for (uint32_t tiles = matching; tiles != 0;) {
                const unsigned tile = std::countr_zero(tiles);
                const uint32_t first_tile = uint32_t{1} << tile;
                const int span = (pairs & first_tile) != 0 ? 2 : 1;
                const uint32_t group = ((uint32_t{1} << span) - 1) << tile;
                const int x = tile * tile_width_;
                const auto bytes = std::min(span * tile_width_, width_ - x) * sizeof(*next);
                if (std::memcmp(next + x, shown + x, bytes) != 0) {
                    matching &= ~group;
                }
                tiles &= ~group;
            }
        }
        damage_rows_[row] = drawn & ~matching;
    }
}

void Canvas::viewport(PixelRect rect, bool mirror_h, bool mirror_v)
{
    const int left = std::clamp(rect.x, 0, width_);
    const int right = std::clamp(rect.x + rect.w, left, width_);
    const int top = std::clamp(rect.y, 0, height_);
    const int bottom = std::clamp(rect.y + rect.h, top, height_);
    clip_ = {left, top, right - left, bottom - top};
    mirror_h_ = mirror_h;
    mirror_v_ = mirror_v;
}

void Canvas::full_view()
{
    viewport({0, 0, width_, height_});
}

template<typename Write>
void Canvas::visit_tiles(int row, uint32_t tiles, Write write)
{
    if (has_occlusion_) {
        tiles &= ~occluded_rows_[row];
    }
    const int bottom = std::min(height_, (row + 1) * tile_height);
    while (tiles != 0) {
        const int first = std::countr_zero(tiles);
        const int end = first + std::countr_one(tiles >> first);
        const int left = first * tile_width_;
        const int right = std::min(width_, end * tile_width_);
        for (int y = row * tile_height; y < bottom; ++y) {
            write(pixels_ + y * width_ + left, right - left);
        }
        tiles &= ~tile_mask(first, end - 1);
    }
}

void Canvas::occlude_round_rect(PixelRect area, int radius)
{
    if (!dirty_rows_ || area.w < tile_width_ || area.h < tile_height) {
        return;
    }
    if (!has_occlusion_) {
        if (!occluded_rows_) {
            occluded_rows_.reset(new (std::nothrow) uint32_t[tile_rows_]);
            if (!occluded_rows_) {
                return;
            }
        }
        std::fill_n(occluded_rows_.get(), tile_rows_, 0);
        has_occlusion_ = true;
    }
    radius = std::clamp(radius, 0, std::min(area.w, area.h) / 2);
    const int top = (std::max(0, area.y) + tile_height - 1) / tile_height;
    const int bottom = std::min(height_, area.y + area.h) / tile_height;
    for (int row = top; row < bottom; ++row) {
        const int corner = std::min(row * tile_height - area.y, area.y + area.h - (row + 1) * tile_height);
        const int inset = round_inset(corner, radius);
        const int first = (std::max(0, area.x + inset) + tile_width_ - 1) / tile_width_;
        const int end = std::min(width_, area.x + area.w - inset) / tile_width_;
        if (first < end) {
            occluded_rows_[row] |= tile_mask(first, end - 1);
        }
    }
}

bool Canvas::occluded(PixelRect area) const
{
    const auto tiles = tile_mask(area.x / tile_width_, (area.x + area.w - 1) / tile_width_);
    const int last = (area.y + area.h - 1) / tile_height;
    for (int row = area.y / tile_height; row <= last; ++row) {
        if ((occluded_rows_[row] & tiles) != tiles) {
            return false;
        }
    }
    return true;
}

void Canvas::finish_background(PixelRect area, uint16_t color, unsigned alpha)
{
    const auto bounds = clipped(area);
    if (!has_occlusion_ || bounds.w != width_ || bounds.h != height_ || alpha >= 255) {
        has_occlusion_ = false;
        rect(area, color, alpha);
        return;
    }
    mark_dirty(bounds);
    std::array<uint16_t, 32> red, blue;
    std::array<uint16_t, 64> green;
    for (unsigned i = 0; i < red.size(); ++i) {
        const auto mixed = mix565((i << 11) | i, color, alpha);
        red[i] = mixed & 0xf800;
        blue[i] = mixed & 0x001f;
    }
    for (unsigned i = 0; i < green.size(); ++i) {
        green[i] = mix565(i << 5, color, alpha) & 0x07e0;
    }
    const uint16_t black = red[0] | green[0] | blue[0];
    const auto all = tile_mask(0, (width_ - 1) / tile_width_);
    for (int row = 0; row < tile_rows_; ++row) {
        visit_tiles(row, all, [&](uint16_t* pixels, int count) {
            for (int i = 0; i < count; ++i) {
                const auto p = pixels[i];
                pixels[i] = p == 0 ? black : red[p >> 11] | green[(p >> 5) & 63] | blue[p & 31];
            }
        });
    }
    has_occlusion_ = false;
}

void Canvas::clear(uint16_t color)
{
    const auto count = static_cast<size_t>(width_) * height_;
    if (color != 0) {
        std::fill_n(pixels_, count, color);
        whole_frame_dirty_ = true;
        whole_frame_damage_ = true;
        return;
    }

    whole_frame_damage_ = !dirty_rows_ || whole_frame_dirty_;
    if (whole_frame_damage_) {
        std::memset(pixels_, 0, count * sizeof(*pixels_));
        if (dirty_rows_) {
            std::fill_n(dirty_rows_.get(), tile_rows_, 0);
            whole_frame_dirty_ = false;
        }
        return;
    }

    for (int row = 0; row < tile_rows_; ++row) {
        const uint32_t remaining = dirty_rows_[row];
        damage_rows_[row] = remaining;
        dirty_rows_[row] = 0;
        visit_tiles(row, remaining, [](uint16_t* pixels, int count) {
            std::memset(pixels, 0, count * sizeof(*pixels));
        });
    }
}

void Canvas::mark_dirty(PixelRect r)
{
    if (!dirty_rows_ || whole_frame_dirty_) {
        return;
    }
    const uint32_t tiles = tile_mask(r.x / tile_width_, (r.x + r.w - 1) / tile_width_);
    const int end = (r.y + r.h - 1) / tile_height;
    for (int row = r.y / tile_height; row <= end; ++row) {
        dirty_rows_[row] |= tiles;
        if (!whole_frame_damage_) {
            damage_rows_[row] |= tiles;
        }
    }
}

PixelRect Canvas::clipped(PixelRect r) const
{
    const int left = std::max(r.x, clip_.x);
    const int right = std::min(r.x + r.w, clip_.x + clip_.w);
    const int top = std::max(r.y, clip_.y);
    const int bottom = std::min(r.y + r.h, clip_.y + clip_.h);
    return {left, top, right - left, bottom - top};
}

PixelRect Canvas::mirrored(PixelRect r) const
{
    if (mirror_h_) {
        r.x = 2 * clip_.x + clip_.w - r.x - r.w;
    }
    if (mirror_v_) {
        r.y = 2 * clip_.y + clip_.h - r.y - r.h;
    }
    return r;
}

void Canvas::rect(PixelRect r, uint16_t color, unsigned alpha)
{
    r = mirrored(clipped(r));
    if (r.w <= 0 || r.h <= 0 || alpha == 0) {
        return;
    }
    mark_dirty(r);
    for (int y = r.y; y < r.y + r.h; ++y) {
        auto* row = pixels_ + y * width_ + r.x;
        if (alpha >= 255) {
            std::fill_n(row, r.w, color);
        } else {
            for (int x = 0; x < r.w; ++x) {
                row[x] = mix565(row[x], color, alpha);
            }
        }
    }
}

void Canvas::outline(PixelRect r, uint16_t color)
{
    round_outline(r, 0, color);
}

void Canvas::round_rect(PixelRect r, int radius, uint16_t color, unsigned alpha)
{
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    radius = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    rect({r.x, r.y + radius, r.w, r.h - 2 * radius}, color, alpha);
    for (int y = 0; y < radius; ++y) {
        const int inset = round_inset(y, radius);
        rect({r.x + inset, r.y + y, r.w - 2 * inset, 1}, color, alpha);
        rect({r.x + inset, r.y + r.h - 1 - y, r.w - 2 * inset, 1}, color, alpha);
    }
}

void Canvas::round_outline(PixelRect r, int radius, uint16_t color, unsigned alpha)
{
    if (r.w <= 2 || r.h <= 2) {
        round_rect(r, radius, color, alpha);
        return;
    }
    radius = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    for (int y = 0; y < r.h; ++y) {
        const int corner = std::min(y, r.h - 1 - y);
        const int inset = round_inset(corner, radius);
        if (corner == 0) {
            rect({r.x + inset, r.y + y, r.w - 2 * inset, 1}, color, alpha);
        } else {
            const int side = std::max(1, 1 + round_inset(corner - 1, radius - 1) - inset);
            rect({r.x + inset, r.y + y, side, 1}, color, alpha);
            rect({r.x + r.w - inset - side, r.y + y, side, 1}, color, alpha);
        }
    }
}

void Canvas::dim_rect(PixelRect area, unsigned alpha)
{
    rect(area, 0, alpha);
}

void Canvas::dim_ellipse(Pixels center, Pixels radius, bool black_background)
{
    const PixelRect area = clipped({center.x - radius.x, center.y - radius.y, 2 * radius.x, 2 * radius.y});
    if (area.w <= 0 || area.h <= 0) {
        return;
    }
    const bool sparse = black_background && dirty_rows_ && !whole_frame_dirty_;
    const int right = area.x + area.w;
    const uint32_t visible_tiles = sparse ? tile_mask(area.x / tile_width_, (right - 1) / tile_width_) : 0;
    if (!black_background) {
        mark_dirty(area);
    }
    for (int y = area.y; y < area.y + area.h; ++y) {
        const uint32_t written = sparse ? visible_tiles & dirty_rows_[y / tile_height] : 0;
        if (sparse && written == 0) {
            continue;
        }
        const int row_index = std::abs(2 * y + 1 - 2 * center.y) * kVignetteHalfHeight / (2 * radius.y);
        const auto& spans = kVignetteWidths[row_index];
        auto* row = pixels_ + y * width_;
        const auto shade = [&](int left, int end, unsigned alpha) {
            left = std::max(left, area.x);
            end = std::min(end, right);
            if (left >= end || (sparse && (written & tile_mask(left / tile_width_, (end - 1) / tile_width_)) == 0)) {
                return;
            }
            for (int x = left; x < end; ++x) {
                if (row[x] != 0) {
                    row[x] = mix565(row[x], 0, alpha);
                }
            }
        };
        for (int i = 0; i < kVignetteLevels && spans[i] != 0; ++i) {
            const int outer = spans[i] * radius.x / kVignetteHalfWidth;
            const int inner = i + 1 < kVignetteLevels ? spans[i + 1] * radius.x / kVignetteHalfWidth : 0;
            const unsigned alpha = (i + 1) * 179 / kVignetteLevels;
            if (inner == 0) {
                shade(center.x - outer, center.x + outer, alpha);
                break;
            }
            shade(center.x - outer, center.x - inner, alpha);
            shade(center.x + inner, center.x + outer, alpha);
        }
    }
}

void Canvas::line(Pixels start, Pixels end, uint16_t color, unsigned alpha)
{
    if (start.y == end.y) {
        rect({std::min(start.x, end.x), start.y, std::abs(end.x - start.x) + 1, 1}, color, alpha);
        return;
    }
    if (start.x == end.x) {
        rect({start.x, std::min(start.y, end.y), 1, std::abs(end.y - start.y) + 1}, color, alpha);
        return;
    }
    const int dx = std::abs(end.x - start.x);
    const int dy = -std::abs(end.y - start.y);
    const int sx = start.x < end.x ? 1 : -1;
    const int sy = start.y < end.y ? 1 : -1;
    int error = dx + dy;
    while (true) {
        rect({start.x, start.y, 1, 1}, color, alpha);
        if (start.x == end.x && start.y == end.y) {
            return;
        }
        const int step = 2 * error;
        if (step >= dy) {
            error += dy;
            start.x += sx;
        }
        if (step <= dx) {
            error += dx;
            start.y += sy;
        }
    }
}

void Canvas::stroke(Point start, Point end, float width, uint16_t color, unsigned alpha, bool glow)
{
    const Point points[]{start, end};
    polyline(points, 2, width, color, alpha, glow);
}

void Canvas::dot(Point center, float radius, uint16_t color, unsigned alpha, bool glow)
{
    polyline(&center, 1, radius * 2.0f, color, alpha, glow);
}

#if defined(ESP_PLATFORM) && defined(TT_FAST_POLYLINE)
IRAM_ATTR
#endif
void Canvas::polyline(const Point* points, int count, float width, uint16_t color, unsigned alpha, bool glow)
{
    struct Segment {
        float x, y, dx, dy, inverse, inverse_dy;
        int first_row, last_row;
    };
    constexpr int max_segments = 20;
    constexpr int falloff_steps = 48;
    constexpr int opaque = 32;
    if (count <= 0 || alpha == 0 || !coverage_row_) {
        return;
    }
    const float radius = width * 0.5f;
    const float glow_spread = std::min(kGlowSpread, radius * kGlowSpreadPerRadius);
    glow = glow && glow_spread > 0.0f;
    const float halo = glow ? radius + glow_spread : radius;
    const float outer = std::max(halo, radius + 0.5f);
    const float outer_squared = outer * outer;
    const float inner = std::max(0.0f, radius - 0.5f);
    const float inner_squared = inner * inner;
    const float falloff_band = outer_squared - inner_squared;
    const float falloff_scale = static_cast<float>(falloff_steps) / falloff_band;

    struct Falloff {
        float width = -1.0f;
        unsigned alpha = 0;
        bool glow = false;
        uint8_t solid = 0;
        uint8_t levels[falloff_steps + 1]{};
    };
    static std::array<Falloff, 64> falloff_cache;
    const uint32_t width_bits = std::bit_cast<uint32_t>(width);
    const uint32_t cache_key = width_bits ^ (width_bits >> 8) ^ (width_bits >> 16) ^
                               (alpha * 13u) ^ (glow ? 37u : 0u);
    Falloff& falloff = falloff_cache[cache_key % falloff_cache.size()];
    if (falloff.width != width || falloff.alpha != alpha || falloff.glow != glow) {
        const float level_scale = static_cast<float>(alpha) * (static_cast<float>(opaque) / 255.0f);
        const float band_step = falloff_band / static_cast<float>(falloff_steps);
        for (int i = 0; i < falloff_steps; ++i) {
            const float distance = fast_sqrt(inner_squared + (static_cast<float>(i) + 0.5f) * band_step);
            float level = std::clamp(radius + 0.5f - distance, 0.0f, 1.0f);
            if (glow) {
                level = std::max(level,
                                 std::clamp((halo - distance) * (kGlowStrength / glow_spread), 0.0f, kGlowStrength));
            }
            falloff.levels[i] = static_cast<uint8_t>(level * level_scale + 0.5f);
        }
        falloff.levels[falloff_steps] = 0;
        falloff.solid = static_cast<uint8_t>(std::min(1.0f, radius + 0.5f - inner) * level_scale + 0.5f);
        falloff.width = width;
        falloff.alpha = alpha;
        falloff.glow = glow;
    }
    const uint8_t solid = falloff.solid;
    const uint8_t* const levels = falloff.levels;

    Segment segments[max_segments];
    const int segment_count = std::min(max_segments, std::max(1, count - 1));
    float left = points[0].x;
    float right = points[0].x;
    float top = points[0].y;
    float bottom = points[0].y;
    for (int i = 0; i < segment_count; ++i) {
        const Point a = points[i];
        const Point b = points[std::min(i + 1, count - 1)];
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float length_squared = dx * dx + dy * dy;
        segments[i] = {a.x, a.y, dx, dy, length_squared > 0.0f ? 1.0f / length_squared : 0.0f,
                       dy != 0.0f ? 1.0f / dy : 0.0f, fast_floor(std::min(a.y, b.y) - outer),
                       fast_floor(std::max(a.y, b.y) + outer)};
        left = std::min({left, a.x, b.x});
        right = std::max({right, a.x, b.x});
        top = std::min({top, a.y, b.y});
        bottom = std::max({bottom, a.y, b.y});
    }
    const auto bounds = clipped({fast_floor(left - outer), fast_floor(top - outer),
                                 fast_floor(right - left + 2.0f * outer) + 2,
                                 fast_floor(bottom - top + 2.0f * outer) + 2});
    if (bounds.w <= 0 || bounds.h <= 0 || (has_occlusion_ && occluded(mirrored(bounds)))) {
        return;
    }
    int band_y = -1;
    int band_left = width_;
    int band_right = -1;
    const auto finish_band = [&] {
        if (band_left <= band_right) {
            mark_dirty({band_left, band_y * tile_height, band_right - band_left + 1, 1});
        }
    };

    const uint32_t spread_color = spread565(color);
    uint8_t* const coverage = coverage_row_.get();
    const int mirror_origin = 2 * clip_.x + clip_.w - 1;
    const int target_step = mirror_h_ ? -1 : 1;
    for (int y = bounds.y; y < bounds.y + bounds.h; ++y) {
        const float center_y = static_cast<float>(y) + 0.5f;
        int row_first = bounds.x + bounds.w;
        int row_last = bounds.x - 1;
        for (int i = 0; i < segment_count; ++i) {
            const Segment& segment = segments[i];
            if (y < segment.first_row || y > segment.last_row) {
                continue;
            }
            const float offset_y = center_y - segment.y;
            float near_t = 0.0f;
            float far_t = 1.0f;
            if (segment.dy != 0.0f) {
                near_t = std::clamp((offset_y - outer) * segment.inverse_dy, 0.0f, 1.0f);
                far_t = std::clamp((offset_y + outer) * segment.inverse_dy, 0.0f, 1.0f);
            }
            const float near_x = segment.x + segment.dx * near_t;
            const float far_x = segment.x + segment.dx * far_t;
            const int first = std::max(bounds.x, fast_floor(std::min(near_x, far_x) - outer));
            const int last = std::min(bounds.x + bounds.w - 1, fast_floor(std::max(near_x, far_x) + outer));
            if (first > last) {
                continue;
            }
            row_first = std::min(row_first, first);
            row_last = std::max(row_last, last);

            float px = static_cast<float>(first) + 0.5f - segment.x;
            float along = (px * segment.dx + offset_y * segment.dy) * segment.inverse;
            const float along_step = segment.dx * segment.inverse;
            for (int x = first; x <= last; ++x, px += 1.0f, along += along_step) {
                float ex = px;
                float ey = offset_y;
                if (along >= 1.0f) {
                    ex -= segment.dx;
                    ey -= segment.dy;
                } else if (along > 0.0f) {
                    ex -= segment.dx * along;
                    ey -= segment.dy * along;
                }
                const float distance_squared = ex * ex + ey * ey;
                if (distance_squared >= outer_squared) {
                    continue;
                }
                const uint8_t level =
                    distance_squared <= inner_squared
                        ? solid
                        : levels[std::min(falloff_steps,
                                           static_cast<int>((distance_squared - inner_squared) * falloff_scale))];
                coverage[x] = std::max(coverage[x], level);
            }
        }
        if (row_first > row_last) {
            continue;
        }
        const int target_y = mirror_v_ ? 2 * clip_.y + clip_.h - 1 - y : y;
        const int tile_row = target_y / tile_height;
        if (band_y != tile_row) {
            finish_band();
            band_y = tile_row;
            band_left = width_;
            band_right = -1;
        }
        band_left = std::min(band_left, mirror_h_ ? mirror_origin - row_last : row_first);
        band_right = std::max(band_right, mirror_h_ ? mirror_origin - row_first : row_last);
        auto* row = pixels_ + target_y * width_;
        int target_x = mirror_h_ ? mirror_origin - row_first : row_first;
        for (int x = row_first; x <= row_last; ++x, target_x += target_step) {
            const unsigned level = coverage[x];
            if (level == 0) {
                continue;
            }
            coverage[x] = 0;
            auto& pixel = row[target_x];
            pixel = level >= opaque ? color : mix565_32(pixel, spread_color, level);
        }
    }
    finish_band();
}

template<typename Decode>
void Canvas::filtered_glyph(Pixels origin, PixelRect ink, uint16_t color, unsigned alpha,
                            PixelFraction fraction, Decode decode)
{
    const auto source = clipped({origin.x + ink.x, origin.y + ink.y, ink.w + 1, ink.h + 1});
    if (source.w <= 0 || source.h <= 0) {
        return;
    }
    const auto destination = mirrored(source);
    if (has_occlusion_ && occluded(destination)) {
        return;
    }
    mark_dirty(destination);
    constexpr int max_width = std::max({clock_large_digit_width, clock_small_digit_width, scene_small_cell,
                                        ui_large_cell * 3, ui_small_cell, mono_width_large + 2 * halo_padding});
    uint8_t rows[2][max_width + 2]{};
    const int left = source.x - origin.x;
    const int end_y = source.y + source.h - origin.y;
    const int dx = mirror_h_ ? -1 : 1;
    const int dy = mirror_v_ ? -1 : 1;
    const int start_x = destination.x + (mirror_h_ ? destination.w - 1 : 0);
    const int start_y = destination.y + (mirror_v_ ? destination.h - 1 : 0);
    const auto interpolate = [](unsigned a, unsigned b, unsigned t) { return a * (256 - t) + b * t; };
    for (int y = 0; y < end_y; ++y) {
        auto* row = rows[y & 1] + 1;
        auto* above = rows[(y + 1) & 1] + 1;
        std::fill_n(row, max_width, 0);
        if (y < ink.y + ink.h) {
            decode(row, y);
        }
        const int index = origin.y + y - source.y;
        if (index < 0) {
            continue;
        }
        auto* out = pixels_ + (start_y + index * dy) * width_ + start_x;
        for (int x = left; x < left + source.w; ++x) {
            const auto current = interpolate(row[x], row[x - 1], fraction.x);
            const auto previous = interpolate(above[x], above[x - 1], fraction.x);
            const auto coverage = (interpolate(current, previous, fraction.y) + 32768) >> 16;
            if (coverage) {
                auto& pixel = out[(x - left) * dx];
                pixel = blend(pixel, color, (coverage * alpha + 127) / 255);
            }
        }
    }
}

template<unsigned Bits, bool Sparse>
void Canvas::bitmap(Pixels origin, const uint8_t* data, int width, PixelRect ink, uint16_t color,
                    unsigned alpha, const uint8_t* coverage, PixelFraction fraction)
{
    constexpr int pixels_per_byte = 8 / Bits;
    constexpr unsigned level_mask = (1u << Bits) - 1;
    const int stride = (width + pixels_per_byte - 1) / pixels_per_byte;
    if (fraction.x || fraction.y) {
        filtered_glyph(origin, ink, color, alpha, fraction, [&](uint8_t* row, int) {
            unsigned blocks = Sparse ? read_row_mask(data, stride) : (1u << stride) - 1;
            for (; blocks; blocks &= blocks - 1) {
                const int first = std::countr_zero(blocks) * pixels_per_byte;
                unsigned packed = *data++;
                for (int i = first; i < std::min(first + pixels_per_byte, width); ++i) {
                    row[i] = coverage[packed & level_mask];
                    packed >>= Bits;
                }
            }
        });
        return;
    }
    const auto source = clipped({origin.x + ink.x, origin.y + ink.y, ink.w, ink.h});
    if (source.w <= 0 || source.h <= 0) {
        return;
    }
    const auto destination = mirrored(source);
    if (has_occlusion_ && occluded(destination)) {
        return;
    }
    mark_dirty(destination);
    const int first_x = source.x - origin.x;
    const int end_x = first_x + source.w;
    const int skip_rows = source.y - origin.y;
    if constexpr (Sparse) {
        for (int y = 0; y < skip_rows; ++y) {
            const auto mask = read_row_mask(data, stride);
            data += std::popcount(mask);
        }
    } else {
        data += skip_rows * stride;
    }
    struct Level {
        unsigned alpha;
        uint16_t on_black;
    };
    Level shades[1u << Bits];
    for (unsigned i = 0; i <= level_mask; ++i) {
        const unsigned amount = (coverage[i] * alpha + 127) / 255;
        shades[i] = {amount, mix565(0, color, amount)};
    }
    const int step_x = mirror_h_ ? -1 : 1;
    const int step_y = mirror_v_ ? -1 : 1;
    const int destination_x = destination.x + (mirror_h_ ? destination.w - 1 : 0);
    const int destination_y = destination.y + (mirror_v_ ? destination.h - 1 : 0);
    for (int y = 0; y < source.h; ++y) {
        auto* row = pixels_ + (destination_y + y * step_y) * width_ + destination_x;
        const auto draw_pixel = [&](int x, unsigned value) {
            const auto& level = shades[value];
            if (level.alpha != 0 && x >= first_x && x < end_x) {
                auto& pixel = row[(x - first_x) * step_x];
                pixel = pixel == 0 ? level.on_black : blend(pixel, color, level.alpha);
            }
        };
        const auto draw_block = [&](int block, unsigned packed) {
            const int x = block * pixels_per_byte;
            if constexpr (Bits == 4) {
                draw_pixel(x, packed & level_mask);
                draw_pixel(x + 1, packed >> Bits);
            } else {
                while (packed != 0) {
                    const unsigned shift = std::countr_zero(packed) / Bits * Bits;
                    draw_pixel(x + static_cast<int>(shift / Bits), (packed >> shift) & level_mask);
                    packed &= ~(level_mask << shift);
                }
            }
        };
        if constexpr (Sparse) {
            for (auto blocks = read_row_mask(data, stride); blocks != 0; blocks &= blocks - 1) {
                draw_block(std::countr_zero(blocks), *data++);
            }
        } else {
            for (int block = first_x / pixels_per_byte; block <= (end_x - 1) / pixels_per_byte; ++block) {
                draw_block(block, data[block]);
            }
            data += stride;
        }
    }
}

void Canvas::pixel_bitmap(Pixels origin, const uint8_t* data, int width, int height, int scale,
                          uint16_t color, unsigned alpha, PixelFraction fraction)
{
    if (fraction.x || fraction.y) {
        filtered_glyph(origin, {0, 0, width * scale, height * scale}, color, alpha, fraction,
                       [&](uint8_t* row, int y) {
            for (int x = 0; x < width; ++x) {
                const int bit = y / scale * width + x;
                if (data[bit / 8] & (1 << (bit % 8))) {
                    std::fill_n(row + x * scale, scale, 255);
                }
            }
        });
        return;
    }
    const auto bounds = clipped({origin.x, origin.y, width * scale, height * scale});
    if (bounds.w <= 0 || bounds.h <= 0) {
        return;
    }
    mark_dirty(mirrored(bounds));
    const int bottom = bounds.y + bounds.h;
    const int right = bounds.x + bounds.w;
    for (int y = (bounds.y - origin.y) / scale; origin.y + y * scale < bottom; ++y) {
        const int bit = y * width;
        const int shift = bit % 8;
        const auto* bytes = data + bit / 8;
        unsigned row = bytes[0];
        if (shift + width > 8) {
            row |= static_cast<unsigned>(bytes[1]) << 8;
        }
        row = (row >> shift) & ((1u << width) - 1u);
        const int top = std::max(bounds.y, origin.y + y * scale);
        const int end_y = std::min(bottom, origin.y + (y + 1) * scale);
        while (row != 0) {
            const int first = std::countr_zero(row);
            const int end = first + std::countr_one(row >> first);
            row &= ~((1u << end) - 1u);
            const int left = std::max(bounds.x, origin.x + first * scale);
            const int end_x = std::min(right, origin.x + end * scale);
            if (left >= end_x) {
                continue;
            }
            const auto run = mirrored({left, top, end_x - left, end_y - top});
            for (int py = run.y; py < run.y + run.h; ++py) {
                auto* pixel = pixels_ + py * width_ + run.x;
                if (alpha == 255) {
                    std::fill_n(pixel, run.w, color);
                } else {
                    for (int px = 0; px < run.w; ++px) {
                        pixel[px] = blend(pixel[px], color, alpha);
                    }
                }
            }
        }
    }
}

void Canvas::glyph(Pixels origin, uint32_t codepoint, FontFace face, uint16_t color, unsigned alpha,
                   bool glow, PixelFraction fraction)
{
    if (codepoint == ' ' || alpha == 0) {
        return;
    }
    alpha = std::min(alpha, 255u);
    if (is_clock_face(face)) {
        const bool large = face == FontFace::ClockLarge;
        const int digit_width = large ? clock_large_digit_width : clock_small_digit_width;
        const int colon_width = large ? clock_large_colon_width : clock_small_colon_width;
        if (codepoint >= '0' && codepoint <= '9') {
            const auto digit = codepoint - '0';
            const auto* data = large ? clock_large_digits + clock_large_digits_offsets[digit]
                                     : clock_small_digits + clock_small_digits_offsets[digit];
            const auto ink = large ? clock_large_ink[digit] : clock_small_ink[digit];
            bitmap<2, true>(origin, data, digit_width, ink, color, alpha, coverage_2bit, fraction);
        } else if (codepoint == '-') {
            const int height = line_height(face);
            const int w = digit_width * 56 / 100;
            const int h = std::max(3, height / 15);
            origin.x += (digit_width - w) / 2;
            origin.y += height * (large ? 64 : 60) / 100 - h / 2;
            filtered_glyph(origin, {0, 0, w, h}, color, alpha, fraction, [&](uint8_t* row, int y) {
                const int inset = round_inset(std::min(y, h - 1 - y), h / 2);
                std::fill_n(row + inset, w - 2 * inset, 255);
            });
        } else if (codepoint == ':') {
            const auto* data = large ? clock_large_colon : clock_small_colon;
            const auto ink = large ? clock_large_colon_ink : clock_small_colon_ink;
            bitmap<2, true>(origin, data, colon_width, ink, color, alpha, coverage_2bit, fraction);
        }
        return;
    }

    const int scale = ui_scale(face);
    if (scale != 0) {
        const bool large = uses_large_ui_atlas(face);
        const int cell = large ? ui_large_cell : ui_small_cell;
        const int narrow = narrow_index(codepoint, ui_narrow_codepoints);
        if (narrow >= 0) {
            const auto* data = large ? ui_large_narrow[narrow] : ui_small_narrow[narrow];
            pixel_bitmap(origin, data, cell / 2, cell, scale, color, alpha, fraction);
            return;
        }
        const auto* entry = std::lower_bound(std::begin(ui_wide_codepoints), std::end(ui_wide_codepoints), codepoint);
        if (entry != std::end(ui_wide_codepoints) && *entry == codepoint) {
            const auto index = entry - std::begin(ui_wide_codepoints);
            const auto* data = large ? ui_large_wide[index] : ui_small_wide[index];
            pixel_bitmap(origin, data, cell, cell, scale, color, alpha, fraction);
            return;
        }
        const int fallback = '?' - mono_ascii_first;
        origin.x += cell * scale / 4;
        const auto* data = large ? ui_large_narrow[fallback] : ui_small_narrow[fallback];
        pixel_bitmap(origin, data, cell / 2, cell, scale, color, alpha, fraction);
        return;
    }

    const bool large = face == FontFace::EcoLarge;
    int index = narrow_index(codepoint, mono_codepoints);
    if (index < 0) {
        if (face == FontFace::SceneSmall) {
            const auto* entry = std::lower_bound(std::begin(scene_codepoints), std::end(scene_codepoints), codepoint);
            if (entry != std::end(scene_codepoints) && *entry == codepoint) {
                bitmap<2>(origin, scene_small[entry - std::begin(scene_codepoints)],
                          scene_small_cell, {0, 0, scene_small_cell, scene_small_cell}, color, alpha, coverage_2bit, fraction);
                return;
            }
        }
        index = '?' - mono_ascii_first;
    }

    const auto* data = large ? mono_large + mono_large_offsets[index] : mono_small + mono_small_offsets[index];
    const int width = large ? mono_width_large : mono_width_small;
    const int height = large ? mono_height_large : mono_height_small;
    origin.x -= halo_padding;
    origin.y += (line_height(face) - height) / 2 - halo_padding;
    const auto ink = large ? mono_large_ink[index] : mono_small_ink[index];
    bitmap<4, true>(origin, data, width + 2 * halo_padding, ink, color, alpha,
                    glow ? coverage_glow : coverage_mono, fraction);
}

void Canvas::text(Pixels origin, std::string_view text, FontFace face, uint16_t color, unsigned alpha,
                  bool glow, PixelFraction fraction)
{
    const int first_x = origin.x;
    const int height = line_height(face);
    while (!text.empty()) {
        const uint32_t codepoint = next_codepoint(text);
        if (codepoint == '\n') {
            origin.x = first_x;
            origin.y += height;
            continue;
        }
        glyph(origin, codepoint, face, color, alpha, glow, fraction);
        origin.x += advance(codepoint, face);
    }
}

void Canvas::centered(int x, int y, std::string_view value, FontFace face, uint16_t color, unsigned alpha,
                      bool glow, PixelFraction fraction)
{
    text({x - measure(value, face).x / 2, y}, value, face, color, alpha, glow, fraction);
}

Pixels Canvas::measure(std::string_view text, FontFace face)
{
    int width = 0;
    int line_width = 0;
    int height = line_height(face);
    while (!text.empty()) {
        const uint32_t codepoint = next_codepoint(text);
        if (codepoint == '\n') {
            width = std::max(width, line_width);
            line_width = 0;
            height += line_height(face);
            continue;
        }
        line_width += advance(codepoint, face);
    }
    return {std::max(width, line_width), height};
}

int Canvas::line_height(FontFace face)
{
    switch (face) {
    case FontFace::EcoLarge: return mono_height_large;
    case FontFace::EcoSmall: return mono_height_small;
    case FontFace::SceneSmall: return scene_small_cell;
    case FontFace::UiLarge:
    case FontFace::UiSmall:
    case FontFace::UiCompact:
    case FontFace::UiLarge3x:
        return (uses_large_ui_atlas(face) ? ui_large_cell : ui_small_cell) * ui_scale(face);
    case FontFace::ClockLarge: return clock_large_height;
    case FontFace::ClockSmall: return clock_small_height;
    }
    return 0;
}

int Canvas::advance(uint32_t codepoint, FontFace face)
{
    if (face == FontFace::ClockLarge) {
        return codepoint == ':' ? clock_large_colon_width : clock_large_digit_width;
    }
    if (face == FontFace::ClockSmall) {
        return codepoint == ':' ? clock_small_colon_width : clock_small_digit_width;
    }
    if (ui_scale(face) != 0) {
        const int cell = line_height(face);
        return narrow_index(codepoint, ui_narrow_codepoints) >= 0 ? cell / 2 : cell;
    }
    const bool large = face == FontFace::EcoLarge;
    if (narrow_index(codepoint, mono_codepoints) >= 0) {
        return large ? mono_width_large : mono_width_small;
    }
    return large ? 20 : scene_small_cell;
}

uint32_t Canvas::next_codepoint(std::string_view& text)
{
    if (text.empty()) {
        return 0;
    }
    const auto head = static_cast<uint8_t>(text.front());
    text.remove_prefix(1);
    if (head < 0x80) {
        return head;
    }
    if (head < 0xc2 || head > 0xf4) {
        return '?';
    }

    const unsigned count = head < 0xe0 ? 1 : head < 0xf0 ? 2 : 3;
    uint32_t value = head & (0x7fu >> (count + 1));
    for (unsigned i = 0; i < count; ++i) {
        if (text.empty() || (static_cast<uint8_t>(text.front()) & 0xc0) != 0x80) {
            return '?';
        }
        value = (value << 6) | (static_cast<uint8_t>(text.front()) & 0x3f);
        text.remove_prefix(1);
    }
    constexpr uint32_t minimum[] = {0, 0x80, 0x800, 0x10000};
    if (value < minimum[count] || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
        return '?';
    }
    return value;
}

}
