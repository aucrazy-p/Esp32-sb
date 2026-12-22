#pragma once

#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <string_view>

namespace tt {

struct Pixels {
    int x{};
    int y{};
};

struct PixelFraction {
    uint8_t x{};
    uint8_t y{};
};

struct PixelRect {
    int x{};
    int y{};
    int w{};
    int h{};

    bool contains(int px, int py) const;
};

struct Point {
    float x{};
    float y{};
};

enum class FontFace { EcoLarge, EcoSmall, SceneSmall, UiLarge, UiSmall, UiCompact, UiLarge3x, ClockLarge, ClockSmall };

uint16_t mix565(uint16_t from, uint16_t to, unsigned amount);

class Canvas {
public:
    Canvas(uint16_t* pixels, int width, int height);
    Canvas(uint16_t* pixels, int width, int height, std::nothrow_t);
    bool ready() const;
    uint16_t* data() const { return pixels_; }
    // Raw full-frame writers (e.g. imported renderers) must mark the frame dirty.
    void invalidate()
    {
        whole_frame_dirty_ = true;
        whole_frame_damage_ = true;
    }
    void damage_after(const Canvas& previous, bool compare_pixels = false);
    void viewport(PixelRect rect, bool mirror_h = false, bool mirror_v = false);
    void full_view();
#ifndef ESP_PLATFORM
    PixelRect current_view() const { return clip_; }
#endif
    void clear(uint16_t color);
    // Only register opaque foreground fills that will be drawn after finish_background().
    void occlude_round_rect(PixelRect area, int radius);
    void finish_background(PixelRect area, uint16_t color, unsigned alpha);
    void rect(PixelRect rect, uint16_t color, unsigned alpha = 255);
    void outline(PixelRect rect, uint16_t color);
    void round_rect(PixelRect rect, int radius, uint16_t color, unsigned alpha = 255);
    void round_outline(PixelRect rect, int radius, uint16_t color, unsigned alpha = 255);
    void dim_rect(PixelRect rect, unsigned alpha);
    void dim_ellipse(Pixels center, Pixels radius, bool black_background);
    void line(Pixels start, Pixels end, uint16_t color, unsigned alpha = 255);
    void stroke(Point start, Point end, float width, uint16_t color, unsigned alpha = 255, bool glow = false);
    void dot(Point center, float radius, uint16_t color, unsigned alpha = 255, bool glow = false);
    void polyline(const Point* points, int count, float width, uint16_t color, unsigned alpha = 255,
                  bool glow = false);
    void glyph(Pixels origin, uint32_t codepoint, FontFace face, uint16_t color, unsigned alpha = 255,
               bool glow = false, PixelFraction fraction = {});
    void text(Pixels origin, std::string_view text, FontFace face, uint16_t color, unsigned alpha = 255,
              bool glow = false, PixelFraction fraction = {});
    void centered(int x, int y, std::string_view text, FontFace face, uint16_t color, unsigned alpha = 255,
                  bool glow = false, PixelFraction fraction = {});

    static constexpr int tile_height = 4;
    // An empty span requests a full refresh. Otherwise each bit marks one damaged tile in its row.
    std::span<const uint32_t> damage_tile_rows() const
    {
        return whole_frame_damage_ ? std::span<const uint32_t>{}
                                   : std::span<const uint32_t>{damage_rows_.get(), static_cast<size_t>(tile_rows_)};
    }
    int damage_tile_width() const { return tile_width_; }

    static Pixels measure(std::string_view text, FontFace face);
    static int line_height(FontFace face);
    static int advance(uint32_t codepoint, FontFace face);
    static uint32_t next_codepoint(std::string_view& text);

private:
    PixelRect clipped(PixelRect rect) const;
    PixelRect mirrored(PixelRect rect) const;
    bool occluded(PixelRect area) const;
    template<typename Write>
    void visit_tiles(int row, uint32_t tiles, Write write);
    void mark_dirty(PixelRect rect);

    template<typename Decode>
    void filtered_glyph(Pixels origin, PixelRect ink, uint16_t color, unsigned alpha, PixelFraction fraction,
                        Decode decode);
    void pixel_bitmap(Pixels origin, const uint8_t* data, int width, int height, int scale,
                      uint16_t color, unsigned alpha, PixelFraction fraction);

    template<unsigned Bits, bool Sparse = false>
    void bitmap(Pixels origin, const uint8_t* data, int width, PixelRect ink, uint16_t color,
                unsigned alpha, const uint8_t* coverage, PixelFraction fraction);

    uint16_t* pixels_;
    int width_;
    int height_;
    int tile_width_;
    int tile_rows_;
    std::unique_ptr<uint32_t[]> dirty_rows_;
    std::unique_ptr<uint32_t[]> damage_rows_;
    std::unique_ptr<uint32_t[]> occluded_rows_;
    std::unique_ptr<uint8_t[]> coverage_row_;
    PixelRect clip_;
    bool whole_frame_dirty_ = true;
    bool whole_frame_damage_ = true;
    bool has_occlusion_{};
    bool mirror_h_{};
    bool mirror_v_{};
};

}
