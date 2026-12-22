#ifndef TERMTANK_SPECIES_H
#define TERMTANK_SPECIES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "theme_palettes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SPECIES_SILVERFISH = 0,
    SPECIES_NEON_TETRA,
    SPECIES_ANGELFISH,
    SPECIES_MANTA_RAY,
    SPECIES_CRAB,
    SPECIES_JELLYFISH,
    SPECIES_TURTLE,
    SPECIES_PUFFER,
    SPECIES_SEAHORSE,
    SPECIES_SUBMARINE,
    SPECIES_GARDEN_EEL = 10,
    SPECIES_ANGLER = 11,
    SPECIES_COUNT
} SpeciesId;

typedef struct {
    float min;
    float max;
} DepthRange;

typedef enum {
    MOTION_SWIM_STANDARD = 0,
    MOTION_GLIDE_WIDE,
    MOTION_BOTTOM_CRAWL,
    MOTION_JELLY_PULSE,
    MOTION_CRUISE_LINEAR,
    MOTION_BURROW
} MotionStyle;

typedef enum {
    STAGE_JUVENILE = 0,
    STAGE_ADULT,
    STAGE_NEON_EVO
} GrowthStage;

typedef struct {
    SpeciesId    id;
    const char*  name_cn;
    const char*  name_en;
    DepthRange   swim_depth;
    MotionStyle  motion;
    ColorSlot    color_slot;
    ColorSlot    accent_slot;
    uint16_t     unlock_cost;
    uint8_t      capacity_halves;
    bool         is_hidden_egg;
    bool         glow_pulse;
    bool         schooling;
    bool         directional;
    float        base_speed_px;
    float        art_half_width;
    float        art_half_height;
    float        adult_scale;
    float        birth_scale;

    const char*  lore_hint;
    const char*  lore_en;
} SpeciesDef;

static const SpeciesDef TT_SPECIES[] = {
    {
        .id               = SPECIES_SILVERFISH,
        .name_cn          = "小银鱼",
        .name_en          = "Silver Minnow",
        .swim_depth       = {0.06f, 0.30f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_PRIMARY,
        .accent_slot      = COLOR_SLOT_SECONDARY,
        .unlock_cost      = 0,
        .capacity_halves  = 1,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = true,
        .directional      = true,
        .base_speed_px    = 56.0f,
        .art_half_width   = 2.4f,
        .art_half_height  = 0.83f,
        .adult_scale      = 1.0f,
        .birth_scale      = 1.0f,
        .lore_hint        = "结伴巡游的缸内原住民，抢食最积极。",
        .lore_en          = "First in line for food, always in a shoal."
    },

    {
        .id               = SPECIES_NEON_TETRA,
        .name_cn          = "霓虹灯鱼",
        .name_en          = "Neon Tetra",
        .swim_depth       = {0.30f, 0.60f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_SECONDARY,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 0,
        .capacity_halves  = 1,
        .is_hidden_egg    = false,
        .glow_pulse       = true,
        .schooling        = true,
        .directional      = true,
        .base_speed_px    = 64.0f,
        .art_half_width   = 2.0f,
        .art_half_height  = 0.83f,
        .adult_scale      = 0.72f,
        .birth_scale      = 0.8f,
        .lore_hint        = "自带赛博荧光条纹，暗光下格外醒目。",
        .lore_en          = "Neon stripes shine in the dark."
    },

    {
        .id               = SPECIES_ANGELFISH,
        .name_cn          = "热带神仙鱼",
        .name_en          = "Angelfish",
        .swim_depth       = {0.40f, 0.70f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_GOLD,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 25,
        .capacity_halves  = 2,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 38.0f,
        .art_half_width   = 2.17f,
        .art_half_height  = 4.1f,
        .adult_scale      = 0.82f,
        .birth_scale      = 0.68f,
        .lore_hint        = "姿态舒展的慢速巡游者，自带优雅气场。",
        .lore_en          = "A slow swimmer with graceful fins."
    },

    {
        .id               = SPECIES_MANTA_RAY,
        .name_cn          = "深海蝠鲼",
        .name_en          = "Manta Ray",
        .swim_depth       = {0.20f, 0.50f},
        .motion           = MOTION_GLIDE_WIDE,
        .color_slot       = COLOR_SLOT_SECONDARY,
        .accent_slot      = COLOR_SLOT_ACCENT,
        .unlock_cost      = 50,
        .capacity_halves  = 4,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 46.0f,
        .art_half_width   = 3.75f,
        .art_half_height  = 2.95f,
        .adult_scale      = 1.25f,
        .birth_scale      = 0.62f,
        .lore_hint        = "大跨度平滑滑翔，在 3.49 宽屏缸中极具纵深感。",
        .lore_en          = "Glides across the tank on wide fins."
    },

    {
        .id               = SPECIES_CRAB,
        .name_cn          = "底栖螃蟹",
        .name_en          = "Cyber Crab",
        .swim_depth       = {1.00f, 1.00f},
        .motion           = MOTION_BOTTOM_CRAWL,
        .color_slot       = COLOR_SLOT_CORAL,
        .accent_slot      = COLOR_SLOT_GOLD,
        .unlock_cost      = 35,
        .capacity_halves  = 2,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = false,
        .base_speed_px    = 34.0f,
        .art_half_width   = 3.17f,
        .art_half_height  = 2.79f,
        .adult_scale      = 0.62f,
        .birth_scale      = 0.68f,
        .lore_hint        = "驻守底沙的清洁工，双击敲玻璃会吓得横冲直撞。",
        .lore_en          = "Tap twice to send it scurrying."
    },

    {
        .id               = SPECIES_JELLYFISH,
        .name_cn          = "发光水母",
        .name_en          = "Glow Jelly",
        .swim_depth       = {0.42f, 0.62f},
        .motion           = MOTION_JELLY_PULSE,
        .color_slot       = COLOR_SLOT_ACCENT,
        .accent_slot      = COLOR_SLOT_SECONDARY,
        .unlock_cost      = 45,
        .capacity_halves  = 2,
        .is_hidden_egg    = false,
        .glow_pulse       = true,
        .schooling        = false,
        .directional      = false,
        .base_speed_px    = 24.0f,
        .art_half_width   = 2.25f,
        .art_half_height  = 3.42f,
        .adult_scale      = 0.85f,
        .birth_scale      = 0.62f,
        .lore_hint        = "伴随呼吸脉冲明暗漂浮，AMOLED 纯黑背景最佳搭档。",
        .lore_en          = "Pulses softly as it drifts."
    },

    {
        .id               = SPECIES_TURTLE,
        .name_cn          = "迷你海龟",
        .name_en          = "Mini Turtle",
        .swim_depth       = {0.48f, 0.70f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_PRIMARY,
        .accent_slot      = COLOR_SLOT_GOLD,
        .unlock_cost      = 60,
        .capacity_halves  = 4,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 28.0f,
        .art_half_width   = 3.4f,
        .art_half_height  = 1.9f,
        .adult_scale      = 0.86f,
        .birth_scale      = 0.62f,
        .lore_hint        = "节奏最稳的佛系老大哥，从不跟小鱼抢第一口。",
        .lore_en          = "Takes its time, even at dinner."
    },

    {
        .id               = SPECIES_PUFFER,
        .name_cn          = "气鼓河豚",
        .name_en          = "Pufferfish",
        .swim_depth       = {0.30f, 0.55f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_GOLD,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 40,
        .capacity_halves  = 2,
        .is_hidden_egg    = true,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 41.0f,
        .art_half_width   = 2.71f,
        .art_half_height  = 2.50f,
        .adult_scale      = 1.10f,
        .birth_scale      = 0.80f,
        .lore_hint        = "[彩蛋] 短时间连续投喂触发膨胀变圆！",
        .lore_en          = "Feed several times in a row."
    },

    {
        .id               = SPECIES_SEAHORSE,
        .name_cn          = "草丛海马",
        .name_en          = "Seahorse",
        .swim_depth       = {0.45f, 0.75f},
        .motion           = MOTION_JELLY_PULSE,
        .color_slot       = COLOR_SLOT_ACCENT,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 40,
        .capacity_halves  = 2,
        .is_hidden_egg    = true,
        .glow_pulse       = true,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 22.0f,
        .art_half_width   = 1.54f,
        .art_half_height  = 2.38f,
        .adult_scale      = 1.0f,
        .birth_scale      = 0.62f,
        .lore_hint        = "[彩蛋] 水草长高后保持一段时间不修剪，它会悄悄钻出。",
        .lore_en          = "Let the plants grow. Don't trim them yet."
    },

    {
        .id               = SPECIES_SUBMARINE,
        .name_cn          = "微型潜艇",
        .name_en          = "Mini Sub",
        .swim_depth       = {0.08f, 0.50f},
        .motion           = MOTION_CRUISE_LINEAR,
        .color_slot       = COLOR_SLOT_GOLD,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 80,
        .capacity_halves  = 0,
        .is_hidden_egg    = true,
        .glow_pulse       = true,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 34.0f,
        .art_half_width   = 4.04f,
        .art_half_height  = 1.83f,
        .adult_scale      = 1.0f,
        .birth_scale      = 1.0f,
        .lore_hint        = "[彩蛋] 长时间挂机陪伴或整点时刻巡航经过。",
        .lore_en          = "Wait for the top of the hour."
    },

    {
        .id               = SPECIES_GARDEN_EEL,
        .name_cn          = "花园鳗",
        .name_en          = "Garden Eel",
        .swim_depth       = {1.00f, 1.00f},
        .motion           = MOTION_BURROW,
        .color_slot       = COLOR_SLOT_GOLD,
        .accent_slot      = COLOR_SLOT_CORAL,
        .unlock_cost      = 35,
        .capacity_halves  = 2,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = false,
        .base_speed_px    = 0.0f,
        .art_half_width   = 29.0f,
        .art_half_height  = 45.0f,
        .adult_scale      = 1.0f,
        .birth_scale      = 1.0f,
        .lore_hint        = "三条一组守着沙孔，受惊时缩回，等鱼粮沉底。",
        .lore_en          = "Three shy eels share a burrow."
    },

    {
        .id               = SPECIES_ANGLER,
        .name_cn          = "灯笼鱼",
        .name_en          = "Anglerfish",
        .swim_depth       = {0.62f, 0.86f},
        .motion           = MOTION_SWIM_STANDARD,
        .color_slot       = COLOR_SLOT_SECONDARY,
        .accent_slot      = COLOR_SLOT_GOLD,
        .unlock_cost      = 45,
        .capacity_halves  = 2,
        .is_hidden_egg    = false,
        .glow_pulse       = false,
        .schooling        = false,
        .directional      = true,
        .base_speed_px    = 26.6f,
        .art_half_width   = 3.2f,
        .art_half_height  = 2.0f,
        .adult_scale      = 0.83f,
        .birth_scale      = 0.65f,
        .lore_hint        = "提着金色小灯，在水层深处慢慢巡游。",
        .lore_en          = "A tiny light in the depths."
    }
};

static const char* const TT_PERSONALITY_TAGS[] = {
    "干饭王", "社恐潜水员", "巡逻队长", "发呆专家",
    "水草收藏家", "气泡追逐者", "夜行极客", "佛系摸鱼"
};
static const char* const TT_PERSONALITY_EN[] = {
    "Foodie", "Shy diver", "Scout", "Dreamer", "Gardener", "Chaser", "Night owl", "Slacker"
};

#define TT_PERSONALITY_TAG_COUNT (sizeof(TT_PERSONALITY_TAGS) / sizeof(TT_PERSONALITY_TAGS[0]))

static const char* const TT_FISH_MONOLOGUES_ASCII[] = {
    "...", "o.O", "<3", "zZZ", "?!", "~_~", "ping?", "0xFF", "404 food"
};
#define TT_MONOLOGUE_ASCII_COUNT (sizeof(TT_FISH_MONOLOGUES_ASCII) / sizeof(TT_FISH_MONOLOGUES_ASCII[0]))

#ifdef __cplusplus
}

namespace tt {
inline constexpr unsigned kJuvenileBodyStage = 0;
inline constexpr unsigned kAdolescentBodyStage = 1;
inline constexpr unsigned kAdultBodyStage = 2;

inline constexpr float kSeahorseZoom = 0.62f;
inline constexpr float kSeahorseSnoutX = 2.45f;
inline constexpr float kSeahorseSnoutY = -2.0f;
inline constexpr float kSeahorseArtOffsetX = -0.12f;
inline constexpr float kSeahorseArtOffsetY = -0.04f;
inline constexpr float kAnglerLureX = 2.9f;
inline constexpr float kAnglerLureY = -1.7f;
inline constexpr float kAnglerLureSway = 0.25f;
inline constexpr float kAnglerLureRate = 1.1f;
inline constexpr float kAnglerArtOffsetY = 0.44f;

inline constexpr float kGardenEelSpacingPx = 16.0f;
inline constexpr float kGardenEelCenterAboveFloorPx = 39.0f;
inline constexpr float kGardenEelTallHeightPx = 72.0f;
inline constexpr float garden_eel_scale(float cell_width) { return cell_width / 12.0f; }

struct GardenEelLayout {
    unsigned count;
    float height_scale;

    constexpr float offset(unsigned index) const
    {
        return (static_cast<float>(index) - static_cast<float>(count - 1) * 0.5f) * kGardenEelSpacingPx;
    }

    constexpr float height(unsigned index) const
    {
        return (index == 1 || count == 1 ? kGardenEelTallHeightPx : 58.0f) * height_scale;
    }
};

inline constexpr GardenEelLayout garden_eel_layout(unsigned body_stage)
{
    constexpr float height_scales[]{0.7f, 0.85f, 1.0f};
    return {body_stage + 1, height_scales[body_stage]};
}
}
#endif

#endif
