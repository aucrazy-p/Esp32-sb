#pragma once

#include <array>
#include <cstdint>

#include "canvas_rgb565.h"
#include "species.h"

namespace tt {

struct CreaturePose {
    Point center{};
    float unit = 12.0f;
    float size = 1.0f;
    float pitch{};
    float squeeze = 1.0f;
    float beat{};
    float time{};
    float pulse{};
    bool facing_right = true;
    bool special{};
    float seed{};
    bool night{};
    bool neon_evo{};
    unsigned body_stage = kAdultBodyStage;
    float max_text_width{};
    float seahorse_peck_offset{};
    std::array<float, 3> eel_lean{};
    float eel_extension = 1.0f;
    std::array<float, 3> eel_floor_offsets{};
};

struct CreatureColors {
    uint16_t body{};
    uint16_t accent{};
    uint16_t detail{};
    uint16_t eye{};
    unsigned alpha = 255;
    uint16_t sand{};
};

Point specimen_half_extent(SpeciesId species, float unit);

void draw_creature(Canvas& canvas, SpeciesId species, const CreaturePose& pose, const CreatureColors& colors,
                   FontFace face, bool glow);

void draw_specimen(Canvas& canvas, PixelRect area, SpeciesId species, const CreatureColors& colors, FontFace face,
                   float time, bool glow);

}
