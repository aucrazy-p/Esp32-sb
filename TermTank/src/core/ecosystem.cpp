#include "ecosystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>

namespace tt {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kMinimumWeedHeight = 0.04f;
constexpr float kMinimumWeedLimit = 0.50f;
constexpr float kMinimumWeedRate = 0.40f;
constexpr float kMaximumWeedRate = 2.12f;
constexpr float kWeedGrowthFloor = 0.25f;
constexpr float kNightWeedGrowth = 0.3f;
constexpr float kFoodClockClearance = 5.0f;
constexpr float kPrismClockGap = 4.0f;
constexpr float kPrismClockRamp = 24.0f;
constexpr float kClockZoneSink = 10.0f;
constexpr float kClockZoneLateSink = 20.0f;
constexpr float kClockZoneLingerSeconds = 2.5f;
constexpr float kClockClearanceGap = 2.0f;
constexpr float kClockLookAheadNear = 0.8f;
constexpr float kClockLookAheadFar = 1.6f;
constexpr float kClockYieldGain = 0.9f;
constexpr float kPrismFlatCoverage = 0.8f;
constexpr float kClockDimEnter = 0.25f;
constexpr float kClockDimRelease = 0.05f;
constexpr float kOverlapDim = 0.45f;
constexpr float kPrismClockDim = 0.55f;
constexpr float kClockCrossingDim = 0.60f;
constexpr float kClockCrossingFirstDelay = 20.0f;
constexpr float kClockCrossingIntervalMin = 30.0f;
constexpr float kClockCrossingIntervalMax = 50.0f;
constexpr float kRoundClockCrossingIntervalScale = 2.0f;
constexpr float kClockCrossingApproachSeconds = 6.0f;
constexpr float kClockCrossingLimitSeconds = 14.0f;
constexpr float kClockCrossingSpeed = 0.9f;
constexpr float kClockCrossingSteer = 1.5f;
constexpr float kClockCrossingLaneJitter = 0.15f;
constexpr float kClockCrossingLaneTolerance = 10.0f;
constexpr float kClockCrossingEntryTolerance = 12.0f;
constexpr float kClockCrossingWallMargin = 12.0f;
constexpr float kClockCrossingFollowChance = 0.7f;
constexpr size_t kClockCrossingGroup = 4;
constexpr size_t kClockCrossingCandidates = 3;
constexpr float kOverlapBudget = 0.04f;
constexpr float kNeighbourOverlapAllowance = 0.12f;
constexpr float kOverlapAllowanceRelease = 0.3f;
constexpr float kStackedOverlap = 0.15f;
constexpr float kBottomSpacingPerCell = 70.0f / 12.0f;
constexpr float kJellySpaceScale = 1.5f;
constexpr float kOverlapAlignment = 0.9f;
constexpr float kJellyAvoidUrgency = 1.5f;
constexpr float kJellyAvoidFloor = 0.6f;
constexpr float kFoodNoticeFullness = 1.30f;
constexpr float kEelStartleSeconds = 3.2f;
constexpr float kEelOverheadSeconds = 1.6f;
constexpr float kRippleDuration = Ripple::ring_seconds + (Ripple::ring_count - 1) * Ripple::ring_interval;
constexpr float kPufferDuration = 3.5f;
constexpr double kPufferFeedWindow = 12.0;
constexpr double kPufferCooldown = 10.0 * 60.0;
constexpr float kPufferArrivalDistance = 40.0f;
constexpr float kPufferArrivalTimeout = 4.0f;
constexpr float kPufferCameoTimeout = 25.0f;
constexpr float kCameoFadeOut = 0.8f;
constexpr float kSeahorseCameoFadeIn = 0.6f;
constexpr float kSeahorseCameoDuration = 4.8f;
constexpr float kPufferKnockDuration = 2.5f;
constexpr float kSeahorsePeckDuration = 0.5f;
constexpr float kSeahorseRequiredTime = 180.0f;
constexpr uint32_t kAdolescentFeedCount = 5;
constexpr uint32_t kAdultFeedCount = 10;
constexpr float kGrowthRate = 2.0f;
constexpr uint32_t kNeonEvoFeedCount = 40;
constexpr size_t kNeonEvoTankLimit = 3;
constexpr uint32_t kNeonEvoSwapMargin = 20;
constexpr float kMaxPitch = 0.22f;
constexpr float kJellyPulseRate = 4.2f;
constexpr float kMinimumTurnWidth = 0.25f;
constexpr float kSmallFishTurnCooldown = 2.5f;
constexpr float kLargeFishTurnCooldown = 5.0f;
constexpr float kReverseHeadingHold = 0.4f;
constexpr float kSmallFishCruiseHold = 10.0f;
constexpr float kLargeFishCruiseHold = 14.0f;
constexpr float kLevelSwimPull = 0.45f;
constexpr float kDepthRoamRate = 0.035f;
constexpr float kDepthRoamRange = 1.3f;
constexpr float kLaneRoamRange = 0.08f;
constexpr float kSpacingLookAhead = 0.6f;
constexpr float kSchoolAlignRate = 3.0f;
constexpr float kSchoolFollowerCruiseHold = 3.5f;
constexpr float kSchoolBreakMinInterval = 30.0f;
constexpr float kSchoolBreakMaxInterval = 90.0f;
constexpr float kContestedFoodPenalty = 2.5f;
constexpr float kFoodYieldRadius = 24.0f;
constexpr float kOverlapReleaseRate = 16.0f;
constexpr float kOverlapShiftSpeedLimit = 72.0f;
constexpr float kBackwardDrift = 2.0f;
constexpr float kDimFadeSeconds = 0.3f;
constexpr float kStartleWaveSpeed = 700.0f;
constexpr float kFoodSlowRadius = 56.0f;
constexpr float kFoodSnapRadius = 18.0f;
constexpr float kBubbleIntervalMin = 0.36f;
constexpr float kBubbleIntervalMax = 0.54f;
constexpr float kBubbleLifeLimit = 34.0f;
constexpr uint16_t kStarterSpecies = (1u << SPECIES_SILVERFISH) | (1u << SPECIES_NEON_TETRA);
constexpr uint16_t kAllSpecies = (1u << SPECIES_COUNT) - 1;
constexpr uint32_t kMaximumCounter = std::numeric_limits<uint32_t>::max();

struct RoundWeedSlot {
    float angle;
    float min_ratio;
    float max_ratio;
    bool front;
};

constexpr RoundWeedSlot round_weed_slots[]{
    {0.50f, 0.44f, 0.46f, false},
    {0.28f, 0.30f, 0.31f, true},
    {0.72f, 0.30f, 0.31f, false},
    {0.20f, 0.19f, 0.20f, false},
    {0.80f, 0.19f, 0.20f, false},
    {0.12f, 0.075f, 0.08f, true},
    {0.88f, 0.075f, 0.08f, true},
    {0.36f, 0.38f, 0.39f, false},
    {0.64f, 0.38f, 0.39f, true},
    {0.44f, 0.43f, 0.44f, false},
    {0.56f, 0.43f, 0.44f, false},
};
static_assert(std::size(round_weed_slots) == kRoundWeedSlots && kRoundWeedSlots <= kMaxWeeds);

float round_weed_height(size_t index)
{
    return round_weed_slots[index].min_ratio * 0.92f;
}

constexpr Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec operator*(Vec a, float scale) { return {a.x * scale, a.y * scale}; }
constexpr float square(float n) { return n * n; }
constexpr float length_squared(Vec v) { return square(v.x) + square(v.y); }
constexpr float cross(Vec a, Vec b) { return a.x * b.y - a.y * b.x; }
constexpr float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y; }
constexpr Vec center(Rect rect) { return {rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f}; }

Vec unit(Vec v)
{
    const float length = std::sqrt(length_squared(v));
    return length > 0.001f ? v * (1.0f / length) : Vec{};
}

Vec limit_speed(Vec velocity, float limit)
{
    const float speed_squared = length_squared(velocity);
    return speed_squared > square(limit) ? velocity * (limit / std::sqrt(speed_squared)) : velocity;
}

Vec direction(float radians)
{
    return {std::cos(radians), std::sin(radians)};
}

uint32_t saturating_add(uint32_t counter, uint32_t increment)
{
    return counter + std::min(increment, kMaximumCounter - counter);
}

bool valid_species(SpeciesId species)
{
    return static_cast<unsigned>(species) < SPECIES_COUNT;
}

bool within(float value, float minimum, float maximum)
{
    return value >= minimum && value <= maximum;
}

bool valid_genes(const Genes& genes)
{
    return within(genes.appetite, 0.6f, 1.4f) && within(genes.timidity, 0.5f, 1.5f) &&
           within(genes.curiosity, 0.5f, 1.5f) && within(genes.preferred_depth, 0.15f, 0.85f);
}

Vec remap(Vec point, Rect from, Rect to)
{
    return {to.x + (point.x - from.x) * to.w / from.w,
            to.y + (point.y - from.y) * to.h / from.h};
}

static_assert(std::size(TT_SPECIES) == SPECIES_COUNT);

float swimming_depth(const Fish& fish)
{
    const float gene = std::clamp((fish.genes.preferred_depth - 0.15f) / 0.7f, 0.0f, 1.0f);
    const auto depth = TT_SPECIES[fish.species].swim_depth;
    return std::lerp(depth.min, depth.max, gene);
}

float gradient(uint32_t seed, uint32_t cell)
{
    uint32_t hash = cell * 0x9E3779B9u + seed;
    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    return (hash & 1u) ? 1.0f : -1.0f;
}

float wander_noise(uint32_t seed, float phase)
{
    const auto cell = static_cast<uint32_t>(phase);
    const float fraction = phase - static_cast<float>(cell);
    const float weight = fraction * fraction * fraction * (fraction * (fraction * 6 - 15) + 10);
    return std::lerp(gradient(seed, cell) * fraction,
                     gradient(seed, cell + 1) * (fraction - 1), weight);
}

float round_fish_radius(Vec extents, Vec normal, float radius)
{
    const float support = dot({std::abs(normal.x), std::abs(normal.y)}, extents);
    return std::max(0.0f, std::sqrt(std::max(0.0f, square(support) + square(radius) -
                                                 length_squared(extents))) - support);
}

bool steer_from_wall(Vec& desired, Vec inward, float distance, float range, float speed,
                     float turn_bias, bool can_turn_along_wall)
{
    if (distance >= range) {
        return false;
    }
    const float proximity = std::clamp(1.0f - distance / range, 0.0f, 1.0f);
    const float pressure = proximity * proximity * (3.0f - 2.0f * proximity);
    const float normal_speed = dot(desired, inward);
    const float outward = std::max(0.0f, -normal_speed);
    desired = desired + inward * ((outward * 1.55f + speed * 0.50f) * pressure);
    if (can_turn_along_wall && outward > 0.0f) {
        const Vec tangent{-inward.y, inward.x};
        const float along = dot(desired, tangent);
        const float side = std::abs(along) > 2.0f ? along : turn_bias;
        desired = desired + tangent * std::copysign(outward * pressure, side);
    }
    return normal_speed < 0.0f && pressure > 0.08f;
}

struct Temperament {
    float vigor;
    float rest;
    float reaction;
    float social;
};

constexpr Temperament kTemperaments[]{
    {1.05f, 0.7f, 0.55f, 0.80f}, {0.90f, 1.3f, 1.40f, 0.25f}, {1.15f, 0.5f, 0.90f, 0.70f},
    {0.80f, 2.2f, 1.20f, 0.50f}, {0.95f, 1.6f, 1.00f, 0.50f}, {1.10f, 0.8f, 0.80f, 0.90f},
    {1.00f, 1.0f, 1.00f, 0.60f}, {0.75f, 1.8f, 1.50f, 0.60f},
};
static_assert(std::size(kTemperaments) == TT_PERSONALITY_TAG_COUNT);

const Temperament& temperament(const Fish& fish)
{
    return kTemperaments[fish.personality % std::size(kTemperaments)];
}

struct StrokeProfile {
    float duty;
    float coast;
    float peak;
    float period_min;
    float period_max;
};

StrokeProfile stroke_profile(MotionStyle motion)
{
    switch (motion) {
    case MOTION_GLIDE_WIDE:
        return {0.50f, 0.80f, 1.18f, 2.4f, 3.8f};
    case MOTION_BOTTOM_CRAWL:
        return {0.62f, 0.08f, 1.10f, 1.1f, 2.6f};
    default:
        return {0.34f, 0.58f, 1.45f, 0.9f, 2.1f};
    }
}

float stroke_thrust(float phase, float duty)
{
    return phase < duty ? std::sin(kPi * phase / duty) : 0.0f;
}

float food_perception(Rect water)
{
    return std::clamp(water.w * 0.33f, 95.0f, 155.0f);
}

float smoothstep(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float soft_max(float a, float b, float knee)
{
    const float gap = a - b;
    if (std::abs(gap) >= knee) {
        return std::max(a, b);
    }
    return (a + b) * 0.5f + (square(gap) / knee + knee) * 0.25f;
}

bool crosses_clock(SpeciesId species)
{
    return species == SPECIES_SILVERFISH || species == SPECIES_NEON_TETRA || species == SPECIES_ANGELFISH ||
           species == SPECIES_PUFFER;
}

struct FishBox {
    Vec center;
    Vec half;
    float min_y{};
    float max_y{};

    float top() const { return center.y - half.y; }
    float bottom() const { return center.y + half.y; }
    float quarter_area() const { return half.x * half.y; }
};

struct CollisionCore {
    Vec scale{1.0f, 1.0f};
    Vec offset{};
};

constexpr auto kCollisionCores = [] {
    std::array<CollisionCore, SPECIES_COUNT> cores{};
    cores[SPECIES_MANTA_RAY] = {{0.45f, 0.50f}, {0.30f, 0.0f}};
    cores[SPECIES_JELLYFISH] = {{0.70f, 0.60f}, {0.0f, -0.35f}};
    cores[SPECIES_ANGELFISH] = {{0.75f, 0.60f}};
    cores[SPECIES_TURTLE] = {{0.80f, 0.80f}};
    cores[SPECIES_ANGLER] = {{0.80f, 0.85f}};
    return cores;
}();

FishBox collision_core(const Fish& fish, FishBox box)
{
    const auto& core = kCollisionCores[fish.species];
    const float side = fish.faces_right() ? 1.0f : -1.0f;
    box.center = box.center + Vec{side * core.offset.x * box.half.x, core.offset.y * box.half.y};
    box.half = {box.half.x * core.scale.x, box.half.y * core.scale.y};
    return box;
}

float overlap_area(const FishBox& first, const FishBox& second)
{
    const float width = std::min(first.center.x + first.half.x, second.center.x + second.half.x) -
                        std::max(first.center.x - first.half.x, second.center.x - second.half.x);
    const float height = std::min(first.bottom(), second.bottom()) - std::max(first.top(), second.top());
    return width > 0.0f && height > 0.0f ? width * height : 0.0f;
}

bool significant_overlap(const FishBox& first, const FishBox& second)
{
    return overlap_area(first, second) > std::min(first.quarter_area(), second.quarter_area());
}

bool crawls(const Fish& fish)
{
    return TT_SPECIES[fish.species].motion == MOTION_BOTTOM_CRAWL;
}

bool rests_at_weed(const Fish& fish)
{
    return !crawls(fish) && fish.species != SPECIES_JELLYFISH && fish.species != SPECIES_SUBMARINE;
}

void smooth_pitch(Fish& fish, float dt)
{
    const float angle = std::atan2(fish.velocity.y, std::abs(fish.velocity.x) + 30.0f);
    const float desired = angle * kMaxPitch / (kMaxPitch + std::abs(angle));
    fish.pitch += (desired - fish.pitch) * std::min(1.0f, dt * 3.0f);
}

}

GrowthStage Fish::stage() const
{
    if (neon_evo_) {
        return STAGE_NEON_EVO;
    }
    return feed_count >= kAdultFeedCount ? STAGE_ADULT : STAGE_JUVENILE;
}

unsigned Fish::body_stage() const
{
    if (feed_count >= kAdultFeedCount || species == SPECIES_SUBMARINE) {
        return kAdultBodyStage;
    }
    return feed_count >= kAdolescentFeedCount ? kAdolescentBodyStage : kJuvenileBodyStage;
}

float Fish::target_body_scale() const
{
    const auto& definition = TT_SPECIES[species];
    const auto body = body_stage();
    if (body == kAdultBodyStage) {
        return definition.adult_scale;
    }
    const float ratio = body == kAdolescentBodyStage ? (definition.birth_scale + 1.0f) * 0.5f : definition.birth_scale;
    return definition.adult_scale * ratio;
}

float Fish::body_scale() const
{
    return shown_scale_ > 0.0f ? shown_scale_ : target_body_scale();
}

bool Fish::special_pose() const
{
    return (species == SPECIES_PUFFER && state == FishState::Special) ||
           (species == SPECIES_CRAB && state == FishState::Flee);
}

float Fish::seahorse_peck_offset() const
{
    return peck_time_ > 0.0f ? 5.0f * std::sin(kPi * peck_time_ / kSeahorsePeckDuration) : 0.0f;
}

bool Fish::scripted_movement() const
{
    return state == FishState::Orbit || behavior_ == Behavior::TurtleRise || behavior_ == Behavior::TurtleBreathe ||
           behavior_ == Behavior::TerritoryDash || behavior_ == Behavior::MantaFlip || behavior_ == Behavior::AnglerLure;
}

bool Fish::anchored_seahorse() const
{
    return behavior_ == Behavior::SeahorseAnchored;
}

float Fish::pulse() const
{
    if (TT_SPECIES[species].motion == MOTION_JELLY_PULSE && state == FishState::Special) {
        return std::max(0.0f, std::sin(state_age * kJellyPulseRate));
    }
    return 0.2f + 0.2f * std::sin(animation_time * 1.6f);
}

float Fish::turn_width() const
{
    if (turn_duration <= 0.0f) {
        return 1.0f;
    }
    return std::max(kMinimumTurnWidth, std::abs(std::cos(kPi * turn_age / turn_duration)));
}

float Fish::glow(bool night) const
{
    const float amplitude = night && species == SPECIES_JELLYFISH ? 0.25f : 0.15f;
    const float pulse = TT_SPECIES[species].glow_pulse
                            ? 0.85f + amplitude * std::sin(animation_time * 2.4f)
                            : 1.0f;
    return pulse * (1.0f - dim_level_);
}

float Particle::opacity() const
{
    if (kind == ParticleKind::Bubble) {
        return 1.0f;
    }
    if (kind == ParticleKind::Food) {
        return std::clamp((life - age), 0.0f, 1.0f);
    }
    return std::clamp(1.0f - age / life, 0.0f, 1.0f);
}

bool Ecosystem::init(const BoardProfile& profile, Rect viewport, uint32_t seed,
                     const EcosystemSave* saved, Vec character_cell)
{
    profile_ = &profile;
    character_cell_ = {character_cell.x > 0.0f ? character_cell.x : profile.scene.char_w,
                       character_cell.y > 0.0f ? character_cell.y : profile.scene.char_h};
    viewport_ = viewport;
    update_water_bounds();
    random_state_ = seed ? seed : 0x974cab35u;
    food_ticket_ = 0;
    particle_count_ = 0;
    ripple_count_ = 0;
    urgent_revision_ = 0;
    running_seconds_ = 0;
    seconds_since_feed_ = 0;
    local_day_ = 0;
    today_feed_count_ = 0;
    pending_feed_ = {};
    prism_feed_ = {};
    second_accumulator_ = 0;
    companion_busy_.reset();
    companion_bubble_timer_ = 0.0f;
    bubble_timer_ = kBubbleIntervalMin;
    elapsed_ = 0;
    elapsed_at_sync_ = 0;
    wall_clock_at_sync_ = 0;
    next_submarine_request_ = 0;
    recent_feed_count_ = 0;
    recent_feed_next_ = 0;
    puffer_ready_at_ = 0;
    cameo_active_ = false;
    puffer_pending_ = false;
    submarine_pending_ = false;
    weed_sway_phase_ = 0.0f;
    clock_visible_ = false;
    prism_clock_.reset();
    clock_crossing_timer_ = kClockCrossingFirstDelay;
    overlap_pressure_ = 0.0f;
    daypart_ = Daypart::Day;

    const bool restored = saved && restore(*saved);
    if (!restored) {
        reset_default();
    }
    school_break_timer_ = random(kSchoolBreakMinInterval, kSchoolBreakMaxInterval);
    return restored || saved == nullptr;
}

void Ecosystem::update_water_bounds()
{
    const float margin_x = profile_->scene.safe_margin_px * viewport_.w / profile_->ui.ref_width;
    const float margin_y = profile_->scene.safe_margin_px * viewport_.h / profile_->ui.ref_height;
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        const auto origin = center(viewport_);
        const float radius = std::min(viewport_.w, viewport_.h) * 0.5f - std::min(margin_x, margin_y);
        water_ = {origin.x - radius, origin.y - radius, 2.0f * radius, 2.0f * radius};
        return;
    }
    const float sand = profile_->scene.sand_height_px * viewport_.h / profile_->ui.ref_height;
    water_ = {viewport_.x + margin_x, viewport_.y + margin_y,
              viewport_.w - 2.0f * margin_x, viewport_.h - margin_y - sand};
}

float Ecosystem::floor_at(float x) const
{
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        const auto origin = center(water_);
        const float radius = water_.w * 0.5f;
        const float height = std::sqrt(std::max(0.0f, square(radius) - square(x - origin.x)));
        return origin.y + height;
    }
    return water_.y + water_.h - 2.0f;
}

float Ecosystem::food_ceiling_at(float x) const
{
    const float water_top = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? 2.0f * center(water_).y - floor_at(x) : water_.y;
    return clock_visible_ ? std::max(water_top, clock_boundary(x, kFoodClockClearance) + kFoodClockClearance)
                          : water_top;
}

void Ecosystem::set_viewport(Rect viewport)
{
    if (viewport.x == viewport_.x && viewport.y == viewport_.y &&
        viewport.w == viewport_.w && viewport.h == viewport_.h) {
        return;
    }

    const Rect previous = water_;
    const bool previous_prism_bed = prism_weed_bed();
    viewport_ = viewport;
    update_water_bounds();
    const bool bed_changed = previous_prism_bed != prism_weed_bed();
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.behavior_ != Fish::Behavior::None || fish.state == FishState::Orbit) {
            finish_behavior(fish);
            if (fish.state == FishState::Orbit) {
                fish.state = FishState::Wander;
                fish.state_age = 0.0f;
            }
        }
        fish.position = remap(fish.position, previous, water_);
        if (fish.arriving_) {
            fish.transit_x_ = remap({fish.transit_x_, previous.y}, previous, water_).x;
        } else if (fish.species == SPECIES_GARDEN_EEL) {
            confine(fish);
        }
        fish_[i].flee_origin = remap(fish_[i].flee_origin, previous, water_);
        fish_[i].spacing_push_ = {};
        fish_[i].overlap_shift_ = {};
        fish_[i].overlap_brake_ = 0.0f;
        if (fish_[i].behavior_ == Fish::Behavior::ClockCrossing) {
            finish_behavior(fish_[i]);
        }
        fish_[i].overlap_dimmed_ = false;
        fish_[i].clock_dimmed_ = false;
        fish_[i].dim_level_ = 0.0f;
        fish_[i].clock_zone_time_ = 0.0f;
        if (bed_changed) {
            fish.rest_weed = kMaxWeeds;
            fish.territory_residents_ = 0;
        }
    }
    const float weed_scale = water_.h / previous.h;
    for (auto& weed : weeds_) {
        weed.height *= weed_scale;
        weed.bend_y = water_.y + (weed.bend_y - previous.y) * weed_scale;
    }
    for (auto& weed : prism_weeds_) {
        weed.height *= weed_scale;
        weed.bend_y = water_.y + (weed.bend_y - previous.y) * weed_scale;
    }
    position_weeds();
    for (size_t i = 0; i < particle_count_; ++i) {
        particles_[i].position = remap(particles_[i].position, previous, water_);
    }
    for (size_t i = 0; i < ripple_count_; ++i) {
        ripples_[i].position = remap(ripples_[i].position, previous, water_);
    }
    if (cameo_active_) {
        cameo_.position = remap(cameo_.position, previous, water_);
    }
    if (puffer_pending_ || (cameo_active_ && cameo_.species == SPECIES_PUFFER)) {
        puffer_origin_ = remap(puffer_origin_, previous, water_);
    }
}

void Ecosystem::reset_default()
{
    constexpr float plant_heights[]{0.42f, 0.34f, 0.48f, 0.31f, 0.39f, 0.46f,
                                    0.37f, 0.43f, 0.33f, 0.28f, 0.32f};
    constexpr float square_heights[]{0.55f, 0.44f, 0.58f, 0.30f, 0.22f, 0.27f, 0.25f, 0.46f, 0.36f};
    constexpr SpeciesId starter_fish[]{SPECIES_SILVERFISH, SPECIES_NEON_TETRA, SPECIES_SILVERFISH};
    constexpr Vec starter_positions[]{{0.29f, 0.30f}, {0.49f, 0.53f}, {0.71f, 0.40f}};
    points_ = 20;
    unlocked_mask_ = kStarterSpecies;
    fish_count_ = 0;
    departing_count_ = 0;
    for (size_t i = 0; i < std::size(starter_fish); ++i) {
        spawn_fish(starter_fish[i]);
        auto& fish = fish_[i];
        fish.position = remap(starter_positions[i], {0.f, 0.f, 1.f, 1.f}, water_);
        confine(fish);
    }
    const auto capacity = weed_capacity();
    weed_count_ = profile_->scene.has_wide_aquascape ? std::min(capacity, std::size(plant_heights)) : capacity;
    for (size_t i = 0; i < weed_count_; ++i) {
        const float height = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? round_weed_height(i)
                             : profile_->scene.use_square_weed_heights ? square_heights[std::min(i, std::size(square_heights) - 1)]
                             : plant_heights[std::min(i, std::size(plant_heights) - 1)];
        weeds_[i] = create_weed(height);
    }
    prism_weed_count_ = profile_->scene.prism_square_crop ? kMaxPrismWeeds : 0;
    for (size_t i = 0; i < prism_weed_count_; ++i) {
        prism_weeds_[i] = create_weed(kPrismStarterWeedHeights[i]);
    }
    position_weeds();
}

bool Ecosystem::restore(const EcosystemSave& saved)
{
    const size_t weed_limit = weed_slot_capacity(*profile_);
    if (saved.fish_count > kMaxFish ||
        saved.weed_count > std::min<size_t>(weed_limit, profile_->scene.seaweed_clusters) ||
        saved.prism_weed_count > kMaxPrismWeeds ||
        (saved.unlocked_mask & kStarterSpecies) != kStarterSpecies ||
        (saved.unlocked_mask & ~kAllSpecies) != 0) {
        return false;
    }
    for (size_t i = 0; i < saved.fish_count; ++i) {
        const auto& fish = saved.fish[i];
        if (fish.species >= SPECIES_COUNT || (saved.unlocked_mask & (1u << fish.species)) == 0 ||
            fish.personality >= TT_PERSONALITY_TAG_COUNT || !valid_genes(fish.genes)) {
            return false;
        }
    }
    const auto valid_height = [](float height) {
        return within(height, kMinimumWeedHeight - 0.001f, kMaximumWeedHeight + 0.001f);
    };
    if (!std::all_of(saved.weed_heights.begin(), saved.weed_heights.begin() + saved.weed_count, valid_height) ||
        !std::all_of(saved.prism_weed_heights.begin(),
                     saved.prism_weed_heights.begin() + saved.prism_weed_count, valid_height)) {
        return false;
    }

    points_ = saved.points;
    unlocked_mask_ = saved.unlocked_mask;
    running_seconds_ = saved.running_seconds;
    seconds_since_feed_ = saved.seconds_since_feed;
    local_day_ = saved.local_day;
    today_feed_count_ = saved.today_feed_count;
    fish_count_ = 0;
    departing_count_ = 0;
    for (size_t i = 0; i < saved.fish_count; ++i) {
        const auto& record = saved.fish[i];
        spawn_fish(static_cast<SpeciesId>(record.species));
        auto& fish = fish_[i];
        fish.genes = record.genes;
        fish.feed_count = record.feed_count;
        fish.age_seconds = record.age_seconds;
        fish.birth_unix_seconds = record.birth_unix_seconds;
        fish.born_at = -1.0;
        fish.personality = record.personality;
        fish.position.y = water_.y + water_.h * swimming_depth(fish);
        confine(fish);
    }
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& eel = fish_[i];
        if (eel.species == SPECIES_GARDEN_EEL) {
            eel.position.x = garden_eel_root(eel.position.x);
            confine(eel);
        }
    }
    weed_count_ = saved.weed_count;
    const bool has_traits = saved.has_weed_traits &&
                            (profile_->hardware.shape != SCREEN_SHAPE_ROUND || saved.has_round_weed_traits);
    for (size_t i = 0; i < weed_count_; ++i) {
        weeds_[i] = restore_weed(saved.weed_heights[i], saved.weed_traits[i], has_traits);
    }
    prism_weed_count_ = profile_->scene.prism_square_crop ? saved.prism_weed_count : 0;
    for (size_t i = 0; i < prism_weed_count_; ++i) {
        prism_weeds_[i] = restore_weed(saved.prism_weed_heights[i], saved.prism_weed_traits[i], saved.has_weed_traits);
    }
    position_weeds();
    return true;
}

EcosystemSave Ecosystem::save() const
{
    EcosystemSave snapshot{};
    snapshot.points = points_;
    snapshot.unlocked_mask = static_cast<uint16_t>(unlocked_mask_);
    snapshot.running_seconds = running_seconds_;
    snapshot.seconds_since_feed = seconds_since_feed_;
    snapshot.local_day = local_day_;
    snapshot.today_feed_count = today_feed_count_;
    snapshot.fish_count = static_cast<uint8_t>(fish_count_);
    snapshot.weed_count = static_cast<uint8_t>(weed_count_);
    snapshot.prism_weed_count = static_cast<uint8_t>(prism_weed_count_);
    snapshot.has_weed_traits = true;
    snapshot.has_round_weed_traits = profile_->hardware.shape == SCREEN_SHAPE_ROUND;
    for (size_t i = 0; i < fish_count_; ++i) {
        const auto& fish = fish_[i];
        snapshot.fish[i] = {fish.birth_unix_seconds, fish.genes, fish.feed_count, fish.age_seconds,
                            static_cast<uint8_t>(fish.species), fish.personality};
    }
    const auto pack_traits = [](const Seaweed& weed) {
        const auto rate = std::lround(15.0f * (weed.rate_per_hour - kMinimumWeedRate) /
                                      (kMaximumWeedRate - kMinimumWeedRate));
        const auto limit = std::lround(15.0f * weed.growth_limit_fraction);
        return static_cast<uint8_t>((rate << 4) | limit);
    };
    for (size_t i = 0; i < weed_count_; ++i) {
        snapshot.weed_heights[i] = weeds_[i].height / water_.h;
        snapshot.weed_traits[i] = pack_traits(weeds_[i]);
    }
    for (size_t i = 0; i < prism_weed_count_; ++i) {
        snapshot.prism_weed_heights[i] = prism_weeds_[i].height / water_.h;
        snapshot.prism_weed_traits[i] = pack_traits(prism_weeds_[i]);
    }
    return snapshot;
}

uint32_t Ecosystem::random_u32()
{
    random_state_ ^= random_state_ << 13;
    random_state_ ^= random_state_ >> 17;
    random_state_ ^= random_state_ << 5;
    return random_state_;
}

float Ecosystem::random(float minimum, float maximum)
{
    return std::lerp(minimum, maximum, static_cast<float>(random_u32() >> 8) / 16777216.0f);
}

void Ecosystem::spawn_fish(SpeciesId species, bool arrive)
{
    Fish fish{};
    fish.species = species;
    fish.born_at = elapsed_;
    fish.genes = {random(0.6f, 1.4f), random(0.5f, 1.5f), random(0.5f, 1.5f), random(0.15f, 0.85f)};
    fish.personality = static_cast<uint8_t>(random_u32() % TT_PERSONALITY_TAG_COUNT);
    if (wall_clock_at_sync_ != 0) {
        fish.birth_unix_seconds = wall_clock_at_sync_ + static_cast<uint64_t>(elapsed_ - elapsed_at_sync_);
    }
    fish.position = {water_.x + water_.w * random(0.23f, 0.77f),
                     water_.y + water_.h * swimming_depth(fish)};
    fish.wander_seed = random_u32();
    const float delay_seed = static_cast<float>(fish.wander_seed >> 8) / 16777216.0f;
    switch (species) {
    case SPECIES_CRAB: fish.tail_time = 2.0f * delay_seed; break;
    case SPECIES_TURTLE: fish.behavior_delay_ = std::lerp(60.0f, 120.0f, delay_seed); break;
    case SPECIES_MANTA_RAY: fish.behavior_delay_ = std::lerp(40.0f, 90.0f, delay_seed); break;
    case SPECIES_ANGLER: fish.behavior_delay_ = std::lerp(20.0f, 40.0f, delay_seed); break;
    default: break;
    }
    fish.swim_heading = random(-0.25f, 0.25f) + (fish.wander_seed & 1u ? kPi : 0.0f);
    fish.velocity = direction(fish.swim_heading) * TT_SPECIES[species].base_speed_px;
    fish.facing_right = fish.velocity.x > 0;
    fish.animation_time = random(0.0f, 10.0f);
    fish.wall_turn_side = fish.wander_seed & 2u ? 1.0f : -1.0f;
    const auto stroke = stroke_profile(TT_SPECIES[species].motion);
    fish.stroke_period = random(stroke.period_min, stroke.period_max);
    fish.stroke_phase = random(0.0f, 1.0f);
    if (species == SPECIES_GARDEN_EEL) {
        fish.position.x = garden_eel_root(fish.position.x);
    }
    confine(fish);
    if (arrive && species != SPECIES_GARDEN_EEL) {
        const Vec middle = center(water_);
        const Vec extents = fish_half_extent(fish);
        const bool from_right = fish.position.x > middle.x;
        const float side = from_right ? 1.0f : -1.0f;
        float edge = crawl_right(extents) - middle.x;
        if (profile_->hardware.shape == SCREEN_SHAPE_ROUND && species != SPECIES_CRAB) {
            const float far_y = std::abs(fish.position.y - middle.y) + extents.y;
            edge = std::sqrt(std::max(0.0f, square(water_.w * 0.5f) - square(far_y))) - extents.x;
        }
        const float distance = std::max(std::abs(fish.position.x - middle.x),
                                        edge - 1.5f * character_cell_.x);
        fish.position.x = middle.x + side * distance;
        confine(fish);
        fish.transit_x_ = fish.position.x;
        fish.position.x = transit_exit_x(fish, from_right);
        fish.facing_right = !from_right;
        fish.swim_heading = from_right ? kPi : 0.0f;
        fish.velocity = {0.0f, 0.0f};
        fish.arriving_ = true;
    }
    fish_[fish_count_++] = fish;
}

float Ecosystem::transit_exit_x(const Fish& fish, bool right) const
{
    const float margin = fish_half_extent(fish).x + 4.0f;
    return right ? water_.x + water_.w + margin : water_.x - margin;
}

bool Ecosystem::tick_transit(Fish& fish, float dt)
{
    constexpr float kTransitLimitSeconds = 12.0f;
    const auto& species = TT_SPECIES[fish.species];
    const float side = fish.facing_right ? 1.0f : -1.0f;
    float speed = std::clamp(species.base_speed_px * 1.6f, 45.0f, 100.0f);
    float vertical_speed = 0.0f;
    float response = 3.0f;
    if (fish.arriving_) {
        const float remaining = side * (fish.transit_x_ - fish.position.x);
        const float entry_boost = smoothstep(remaining / 24.0f);
        const float entry_speed = std::clamp(species.base_speed_px * 1.35f, 62.0f, 90.0f);
        speed = std::lerp(species.base_speed_px, entry_speed, entry_boost);
        response = 8.0f;
        if (species.motion == MOTION_SWIM_STANDARD || species.motion == MOTION_GLIDE_WIDE) {
            vertical_speed = -0.44f * speed * entry_boost * (1.0f - entry_boost);
        }
    }
    const Vec desired{side * speed, vertical_speed};
    fish.transit_age_ += dt;
    fish.velocity = fish.velocity + (desired - fish.velocity) * std::min(1.0f, dt * response);
    fish.position = fish.position + fish.velocity * dt;
    smooth_pitch(fish, dt);
    fish.tail_time = std::fmod(fish.tail_time + dt * (1.0f + std::min(2.4f, speed / 20.0f)), 2.0f);
    return side * (fish.position.x - fish.transit_x_) < 0.0f && fish.transit_age_ < kTransitLimitSeconds;
}

void Ecosystem::tick_departing(float dt)
{
    size_t kept = 0;
    for (size_t i = 0; i < departing_count_; ++i) {
        auto& fish = departing_[i];
        fish.knock_flash_time_ = std::max(0.0f, fish.knock_flash_time_ - dt);
        fish.animation_time += dt;
        if (tick_transit(fish, dt)) {
            departing_[kept++] = fish;
        }
    }
    departing_count_ = kept;
}

float Ecosystem::garden_eel_root(float preferred_x) const
{
    const float half_width = TT_SPECIES[SPECIES_GARDEN_EEL].art_half_width * eel_scale();
    const Vec extents{half_width, 0.0f};
    const float left = crawl_left(extents);
    const float right = crawl_right(extents);
    const auto clearance = [&](float x) {
        float gap = 0.0f;
        for (const auto& fish : this->fish()) {
            if (fish.species == SPECIES_CRAB) {
                gap = std::min(gap, std::abs(x - fish.position.x) - half_width - fish_half_extent(fish).x);
            }
        }
        return gap;
    };
    float best_x = std::clamp(preferred_x, left, right);
    float best_gap = clearance(best_x);
    for (float x = left; best_gap < 0.0f && x <= right; x += 1.0f) {
        const float gap = clearance(x);
        if (gap > best_gap) {
            best_gap = gap;
            best_x = x;
        }
    }
    return best_x;
}

Seaweed Ecosystem::create_weed(float relative_height)
{
    Seaweed weed{};
    weed.height = relative_height * water_.h;
    weed.phase = random(0.0f, 2.0f * kPi);
    weed.rate_per_hour = random(kMinimumWeedRate, kMaximumWeedRate);
    weed.growth_limit_fraction = random(0.0f, 1.0f);
    weed.max_ratio = std::lerp(kMinimumWeedLimit, kMaximumWeedHeight, weed.growth_limit_fraction);
    return weed;
}

Seaweed Ecosystem::restore_weed(float relative_height, uint8_t traits, bool has_traits)
{
    auto weed = create_weed(std::clamp(relative_height, kMinimumWeedHeight, kMaximumWeedHeight));
    if (has_traits) {
        weed.rate_per_hour = std::lerp(kMinimumWeedRate, kMaximumWeedRate, (traits >> 4) / 15.0f);
        weed.growth_limit_fraction = (traits & 0x0Fu) / 15.0f;
        weed.max_ratio = std::lerp(kMinimumWeedLimit, kMaximumWeedHeight, weed.growth_limit_fraction);
    }
    return weed;
}

bool Ecosystem::prism_weed_bed() const
{
    return profile_->scene.prism_square_crop && viewport_.w <= viewport_.h;
}

std::span<Seaweed> Ecosystem::active_weeds()
{
    return prism_weed_bed() ? std::span(prism_weeds_).first(prism_weed_count_)
                           : std::span(weeds_).first(weed_count_);
}

std::span<const Seaweed> Ecosystem::weeds() const
{
    return prism_weed_bed() ? std::span(prism_weeds_).first(prism_weed_count_)
                           : std::span(weeds_).first(weed_count_);
}

size_t Ecosystem::weed_capacity() const
{
    if (prism_weed_bed()) {
        return kMaxPrismWeeds;
    }
    return std::min<unsigned>(weed_slot_capacity(*profile_), profile_->scene.seaweed_clusters);
}

float Ecosystem::weed_density() const
{
    float highest = 0.f;
    for (const Seaweed& weed : weeds()) {
        highest = std::max(highest, weed.height);
    }
    return highest / water_.h;
}

void Ecosystem::position_weeds()
{
    constexpr float square_positions[]{0.08f, 0.19f, 0.90f, 0.30f, 0.50f, 0.61f, 0.40f, 0.80f, 0.70f};
    constexpr float wide_positions[]{0.847f, 0.755f, 0.950f, 0.725f, 0.975f, 0.816f,
                                    0.909f, 0.786f, 0.882f, 0.219f, 0.252f, 0.928f};
    constexpr float prism_positions[]{0.50f, 0.22f, 0.78f};
    static_assert(std::size(square_positions) == kSquareWeedSlots);
    static_assert(std::size(wide_positions) == kWideWeedSlots && kWideWeedSlots <= kMaxWeeds);
    static_assert(std::size(prism_positions) == kMaxPrismWeeds);
    const bool prism = prism_weed_bed();
    const auto plants = active_weeds();
    for (size_t i = 0; i < plants.size(); ++i) {
        if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
            const auto& slot = round_weed_slots[i];
            auto& weed = plants[i];
            weed.base = center(water_) + direction(slot.angle * kPi) * (water_.w * 0.5f);
            weed.front = slot.front;
            weed.max_ratio = std::lerp(slot.min_ratio, slot.max_ratio, weed.growth_limit_fraction);
            weed.height = std::min(weed.height, weed.max_ratio * water_.h);
        } else {
            const float ratio = prism ? prism_positions[i] :
                                profile_->scene.has_wide_aquascape ? wide_positions[i] : square_positions[i];
            const float x = water_.x + water_.w * ratio;
            plants[i].base = {x, floor_at(x)};
            plants[i].front = prism ? i == 0 : profile_->scene.has_wide_aquascape ? i == 5 || i == 9 : i == 0 || i == 2;
        }
    }
}

Vec Ecosystem::weed_point(const Seaweed& weed, float fraction) const
{
    const float height = weed.height * fraction;
    const float growth = height / (water_.h * kMaximumWeedHeight);
    const float sway = std::sin(weed_sway_phase_ + weed.phase + growth * 4.0f);
    const float y = weed.base.y - height;
    const float bend = weed.bend == 0.0f ? 0.0f : weed.bend * std::exp(-square((y - weed.bend_y) / 34.0f));
    return {weed.base.x + sway * character_cell_.x * 1.35f * growth + bend, y};
}

void Ecosystem::set_local_day(uint32_t day, bool offset_changed)
{
    if (day != 0) {
        if (!offset_changed && local_day_ != 0 && local_day_ != day) {
            reset_today_feed_count();
        }
        local_day_ = day;
    }
}

void Ecosystem::set_wall_clock(uint64_t unix_seconds)
{
    wall_clock_at_sync_ = valid_wall_clock(unix_seconds) ? unix_seconds : 0;
    elapsed_at_sync_ = elapsed_;
    if (wall_clock_at_sync_ == 0) {
        return;
    }
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.birth_unix_seconds == 0 && fish.born_at >= 0.0) {
            const auto age_seconds = static_cast<uint64_t>(elapsed_ - fish.born_at);
            if (age_seconds < wall_clock_at_sync_) {
                fish.birth_unix_seconds = wall_clock_at_sync_ - age_seconds;
            }
        }
    }
}

void Ecosystem::announce_hour()
{
    if (elapsed_ >= next_submarine_request_) {
        submarine_pending_ = true;
        next_submarine_request_ = elapsed_ + 60.0;
    }
}

void Ecosystem::add_points(uint32_t points)
{
    points_ = saturating_add(points_, points);
}

bool Ecosystem::unlocked(SpeciesId species) const
{
    return valid_species(species) && ((unlocked_mask_ & (1u << species)) != 0);
}

bool Ecosystem::unlock(SpeciesId species)
{
    if (!valid_species(species) || unlocked(species)) {
        return false;
    }
    const auto& definition = TT_SPECIES[species];
    if (definition.is_hidden_egg || points_ < definition.unlock_cost) {
        return false;
    }
    points_ -= definition.unlock_cost;
    unlocked_mask_ |= 1u << species;
    ++urgent_revision_;
    return true;
}

unsigned Ecosystem::fish_capacity_used() const
{
    unsigned used = 0;
    for (const auto& fish : this->fish()) {
        used += TT_SPECIES[fish.species].capacity_halves;
    }
    return used;
}

void Ecosystem::format_fish_capacity(char* buffer, size_t size) const
{
    const unsigned used = fish_capacity_used();
    const unsigned limit = profile_->scene.capacity_halves;
    std::snprintf(buffer, size, "%u%s/%u%s", used / 2, used % 2 ? ".5" : "",
                  limit / 2, limit % 2 ? ".5" : "");
}

FishCapacity Ecosystem::fish_capacity_for(SpeciesId species) const
{
    if (fish_count_ >= std::min<size_t>(kMaxFish, profile_->scene.max_fish_cap)) {
        return FishCapacity::CountLimit;
    }
    if (!valid_species(species) ||
        fish_capacity_used() + TT_SPECIES[species].capacity_halves > profile_->scene.capacity_halves) {
        return FishCapacity::VolumeLimit;
    }
    return FishCapacity::Available;
}

unsigned Ecosystem::fish_stock_cost(SpeciesId species)
{
    const auto& definition = TT_SPECIES[species];
    return definition.is_hidden_egg ? definition.unlock_cost : 0;
}

FishStock Ecosystem::fish_stock(SpeciesId species) const
{
    if (!unlocked(species)) {
        return FishStock::Locked;
    }
    switch (fish_capacity_for(species)) {
    case FishCapacity::CountLimit: return FishStock::CountLimit;
    case FishCapacity::VolumeLimit: return FishStock::VolumeLimit;
    case FishCapacity::Available:
        return points_ < fish_stock_cost(species) ? FishStock::InsufficientPoints : FishStock::Available;
    }
    return FishStock::Locked;
}

FishStock Ecosystem::stock_fish(SpeciesId species)
{
    const auto result = fish_stock(species);
    if (result == FishStock::Available) {
        points_ -= fish_stock_cost(species);
        spawn_fish(species, true);
        ++urgent_revision_;
    }
    return result;
}

void Ecosystem::format_fish_stock(FishStock result, SpeciesId species, char* buffer, size_t size, Translation tr)
{
    if (result == FishStock::VolumeLimit) {
        std::snprintf(buffer, size, tr("空间不够放%s", "No room for %s"),
                      tr(TT_SPECIES[species].name_cn, TT_SPECIES[species].name_en));
        return;
    }
    const char* message = "";
    switch (result) {
    case FishStock::Locked: message = tr("物种尚未解锁", "Still locked"); break;
    case FishStock::CountLimit: message = tr("鱼缸已满", "Tank full"); break;
    case FishStock::InsufficientPoints: message = tr("点数不足", "Not enough points"); break;
    default: break;
    }
    std::snprintf(buffer, size, "%s", message);
}

const Fish* Ecosystem::newest_fish(SpeciesId species) const
{
    const Fish* newest = nullptr;
    for (const auto& fish : this->fish()) {
        if (fish.species == species && (!newest || fish.age_seconds <= newest->age_seconds)) {
            newest = &fish;
        }
    }
    return newest;
}

bool Ecosystem::remove_fish(size_t index)
{
    if (index >= fish_count_) {
        return false;
    }
    std::move(fish_.begin() + index + 1, fish_.begin() + fish_count_, fish_.begin() + index);
    --fish_count_;
    const auto lower = (1u << index) - 1u;
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        const unsigned residents = fish.territory_residents_;
        fish.territory_residents_ = static_cast<uint16_t>((residents & lower) | ((residents >> (index + 1)) << index));
        if (fish.behavior_partner_ == index) {
            finish_behavior(fish);
            if (fish.state == FishState::Orbit) {
                fish.state = FishState::Wander;
                fish.state_age = 0.0f;
            }
        } else if (fish.behavior_partner_ > index && fish.behavior_partner_ != UINT8_MAX) {
            --fish.behavior_partner_;
        }
    }
    ++urgent_revision_;
    return true;
}

bool Ecosystem::depart_fish(size_t index)
{
    if (index >= fish_count_) {
        return false;
    }
    auto fish = fish_[index];
    if (fish.species != SPECIES_GARDEN_EEL) {
        if (departing_count_ == departing_.size()) {
            std::move(departing_.begin() + 1, departing_.end(), departing_.begin());
            --departing_count_;
        }
        const bool right = fish.position.x > center(water_).x;
        finish_behavior(fish);
        fish.state = FishState::Wander;
        fish.arriving_ = false;
        fish.facing_right = right;
        fish.turn_duration = 0.0f;
        fish.transit_x_ = transit_exit_x(fish, right);
        fish.transit_age_ = 0.0f;
        fish.neon_evo_ = false;
        departing_[departing_count_++] = fish;
    }
    return remove_fish(index);
}

bool Ecosystem::add_weed()
{
    if (weeds().size() >= weed_capacity()) {
        return false;
    }
    if (prism_weed_bed()) {
        prism_weeds_[prism_weed_count_++] = create_weed(0.28f);
    } else {
        const float height = profile_->hardware.shape == SCREEN_SHAPE_ROUND ?
                             std::min(0.28f, round_weed_height(weed_count_)) : 0.28f;
        weeds_[weed_count_++] = create_weed(height);
    }
    position_weeds();
    ++urgent_revision_;
    return true;
}

bool Ecosystem::remove_weed(size_t index)
{
    const auto plants = active_weeds();
    if (index >= plants.size()) {
        return false;
    }
    std::move(plants.begin() + index + 1, plants.end(), plants.begin() + index);
    --(prism_weed_bed() ? prism_weed_count_ : weed_count_);
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.state == FishState::RestAtWeed) {
            if (fish.anchored_seahorse() && fish.rest_weed >= index) {
                finish_behavior(fish);
            }
            if (fish.rest_weed == index) {
                fish.rest_weed = kMaxWeeds;
            } else if (fish.rest_weed > index && fish.rest_weed < kMaxWeeds) {
                --fish.rest_weed;
            }
        }
    }
    position_weeds();
    ++urgent_revision_;
    return true;
}

Particle* Ecosystem::spawn_particle(ParticleKind kind, Vec position, Vec velocity, float life, const char* glyph)
{
    size_t index = particle_count_;
    if (index == kMaxParticles) {
        if (kind != ParticleKind::Food && kind != ParticleKind::Feedback) {
            return nullptr;
        }
        const auto first = particles_.begin();
        const auto replace = std::find_if(first, particles_.end(), [](const Particle& particle) {
            return particle.kind != ParticleKind::Food || particle.age >= particle.life;
        });
        if (replace == particles_.end()) {
            return nullptr;
        }
        index = static_cast<size_t>(replace - first);
    } else {
        ++particle_count_;
    }

    auto& particle = particles_[index];
    particle = {};
    particle.position = position;
    particle.velocity = velocity;
    particle.kind = kind;
    particle.life = life;
    particle.glyph = glyph;
    particle.phase = random(0.0f, 2.0f * kPi);
    particle.drift_speed = velocity.y;
    return &particle;
}

Particle* Ecosystem::spawn_food(Vec position, uint8_t variant, bool gold)
{
    const float floor = floor_at(position.x);
    position.y = std::clamp(position.y, food_ceiling_at(position.x), floor);
    const float speed = random(26.0f, 34.0f);
    const float floor_life = gold ? random(14.0f, 18.0f) : random(8.0f, 10.0f);
    const float life = (floor - position.y) / speed + floor_life;
    auto* particle = spawn_particle(ParticleKind::Food, position, {0.0f, speed}, life, nullptr);
    if (particle) {
        particle->variant = variant;
        particle->floor_life = floor_life;
        particle->gold = gold;
        if (++food_ticket_ == 0) {
            ++food_ticket_;
        }
        particle->food_ticket_ = food_ticket_;
    }
    return particle;
}

void Ecosystem::splash_feed(Vec position, FoodPreview preview)
{
    const float inset = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? character_cell_.x : 0.0f;
    position.x = std::clamp(position.x, water_.x + inset, water_.x + water_.w - inset);
    position.y = std::min(std::max(position.y, food_ceiling_at(position.x)), floor_at(position.x));
    for (float spread : {-1.1f, -0.55f, 0.0f, 0.55f, 1.1f}) {
        const Vec velocity = direction(-kPi * 0.5f + spread) * random(40.0f, 70.0f);
        if (auto* splash = spawn_particle(ParticleKind::Splash, position, velocity, 0.6f, nullptr)) {
            splash->food_preview = preview;
        }
    }
}

void Ecosystem::companion_feed()
{
    for (unsigned i = 0; i < 7; ++i) {
        const float x = water_.x + water_.w * std::lerp(0.15f, 0.85f, i / 6.0f);
        spawn_food({x, viewport_.y + viewport_.h / 12.0f}, static_cast<uint8_t>(i % 3), true);
    }
    splash_feed({center(water_).x, viewport_.y + viewport_.h / 12.0f});
}

void Ecosystem::console_feed()
{
    const Vec origin = scattered_feed_point(water_.y + water_.h * random(0.25f, 0.65f));
    const float inset = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? character_cell_.x : 0.0f;
    for (unsigned i = 0; i < 7; ++i) {
        const float x = std::clamp(origin.x + random(-16.0f, 16.0f),
                                   water_.x + inset, water_.x + water_.w - inset);
        const float top = std::max(origin.y - 8.0f, food_ceiling_at(x));
        const float y = top + random(0.0f, 16.0f);
        spawn_food({x, y}, static_cast<uint8_t>(i % 3), true);
    }
    splash_feed(origin);
}

void Ecosystem::preview_feed(Vec position, int64_t pending_until)
{
    preview_feed(position, pending_until, FoodPreview::Cancellable);
}

void Ecosystem::preview_prism_feed(int64_t now)
{
    preview_feed(scattered_feed_point(viewport_.y + 20.0f), now, FoodPreview::Prism);
}

Vec Ecosystem::scattered_feed_point(float y)
{
    const Vec middle = center(water_);
    float half_span = water_.w * 0.35f;
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        const float chord = std::sqrt(std::max(0.0f, square(water_.w * 0.5f) - square(y - middle.y)));
        half_span = std::min(half_span, std::max(0.0f, chord - 2.0f * character_cell_.x));
    }
    return {middle.x + random(-half_span, half_span), y};
}

void Ecosystem::preview_feed(Vec position, int64_t pending_until, FoodPreview preview)
{
    auto& pending = preview == FoodPreview::Prism ? prism_feed_ : pending_feed_;
    commit_pending_feed(pending, preview);
    pending = {pending_until, position};

    const auto hungry = std::ranges::count_if(fish(), [](const Fish& fish) {
        return fish.species != SPECIES_JELLYFISH && fish.fullness < kFoodNoticeFullness;
    });
    const unsigned count = std::clamp<unsigned>((hungry + 1) / 2, 1, 3);
    for (unsigned i = 0; i < count; ++i) {
        const float inset = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? character_cell_.x : 0.0f;
        const float x = std::clamp(position.x + random(-16.0f, 16.0f),
                                   water_.x + inset, water_.x + water_.w - inset);
        if (auto* particle = spawn_food({x, position.y}, static_cast<uint8_t>(i % 3), false)) {
            particle->food_preview = pending_until != 0 ? preview : FoodPreview::None;
        }
    }
    splash_feed(position, pending_until != 0 ? preview : FoodPreview::None);
}

void Ecosystem::cancel_pending_feed()
{
    if (pending_feed_.until == 0) {
        return;
    }
    pending_feed_.until = 0;
    auto first = particles_.begin();
    const auto end = std::remove_if(first, first + particle_count_, [](const Particle& particle) {
        return particle.food_preview == FoodPreview::Cancellable;
    });
    particle_count_ = static_cast<size_t>(end - first);
}

void Ecosystem::confirm_feed_if_due(int64_t now)
{
    if (pending_feed_.until != 0 && now > pending_feed_.until) {
        commit_pending_feed(pending_feed_, FoodPreview::Cancellable);
    }
    if (prism_feed_.until != 0 && now > prism_feed_.until) {
        commit_pending_feed(prism_feed_, FoodPreview::Prism);
    }
}

void Ecosystem::commit_pending_feed(PendingFeed& pending, FoodPreview preview)
{
    if (pending.until == 0) {
        return;
    }
    pending.until = 0;
    for (size_t i = 0; i < particle_count_; ++i) {
        if (particles_[i].food_preview == preview) {
            particles_[i].food_preview = FoodPreview::None;
        }
    }
    seconds_since_feed_ = 0;
    if (elapsed_ < puffer_ready_at_ || puffer_pending_ || (cameo_active_ && cameo_.species == SPECIES_PUFFER)) {
        return;
    }
    recent_feed_times_[recent_feed_next_] = elapsed_;
    recent_feed_next_ = (recent_feed_next_ + 1) % recent_feed_times_.size();
    recent_feed_count_ = std::min(recent_feed_count_ + 1, recent_feed_times_.size());
    if (recent_feed_count_ == recent_feed_times_.size() &&
        elapsed_ - recent_feed_times_[recent_feed_next_] <= kPufferFeedWindow) {
        recent_feed_count_ = 0;
        if (random(0.0f, 1.0f) < 0.60f) {
            puffer_pending_ = true;
            puffer_origin_ = pending.origin;
        }
    }
}

void Ecosystem::knock_center()
{
    knock({viewport_.x + viewport_.w * 0.5f, viewport_.y + viewport_.h * 0.5f});
}

void Ecosystem::knock(Vec position)
{
    if (ripple_count_ == kMaxRipples) {
        std::move(ripples_.begin() + 1, ripples_.end(), ripples_.begin());
        --ripple_count_;
    }
    ripples_[ripple_count_++] = {position, 0.0f};
    hide_garden_eels();

    const float radius = std::min(water_.w, water_.h) * 0.48f;
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        const float distance_sq = length_squared(fish.position - position);
        const bool in_range = distance_sq < square(radius);
        if (fish.species == SPECIES_GARDEN_EEL || (fish.species != SPECIES_CRAB && !in_range)) {
            continue;
        }
        if (in_range) {
            fish.knock_flash_time_ = Fish::kKnockFlashSeconds;
        }
        if (fish.species == SPECIES_PUFFER) {
            if (fish.state != FishState::Special) {
                fish.state = FishState::Special;
                fish.state_age = 0.0f;
                fish.state_limit = kPufferKnockDuration;
                fish.startle_delay = -1.0f;
            }
            continue;
        }
        const float delay = std::sqrt(distance_sq) / kStartleWaveSpeed +
                            random(0.0f, 0.08f) / fish.genes.timidity;
        fish.flee_origin = position;
        fish.startle_delay = fish.startle_delay >= 0.0f ? std::min(fish.startle_delay, delay) : delay;
    }
}

void Ecosystem::hide_garden_eels()
{
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.species == SPECIES_GARDEN_EEL) {
            fish.eel_hold_time_ = kEelStartleSeconds;
        }
    }
}

void Ecosystem::trim(Vec from, Vec to)
{
    const Vec swipe = to - from;
    constexpr int segments = 12;
    const float minimum_height = water_.h * kMinimumWeedHeight;
    for (Seaweed& weed : active_weeds()) {
        if (weed.height <= minimum_height) {
            continue;
        }

        Vec previous = weed.base;
        for (int segment = 1; segment <= segments; ++segment) {
            const float fraction = static_cast<float>(segment) / segments;
            const Vec current = weed_point(weed, fraction);
            const Vec stalk = current - previous;
            const float determinant = cross(swipe, stalk);
            if (std::abs(determinant) > 0.001f) {
                const Vec offset = previous - from;
                const float along_swipe = cross(offset, stalk) / determinant;
                const float along_stalk = cross(offset, swipe) / determinant;
                if (within(along_swipe, 0.0f, 1.0f) && within(along_stalk, 0.0f, 1.0f)) {
                    const float cut = (segment - 1 + along_stalk) / segments;
                    cut_weed(weed, cut, true);
                    break;
                }
            }
            previous = current;
        }
    }
}

bool Ecosystem::cut_weed(Seaweed& weed, float fraction, bool award_points)
{
    const float new_height = std::max(water_.h * kMinimumWeedHeight, weed.height * fraction);
    if (weed.height - new_height < 1.0f) {
        return false;
    }
    const float cut = new_height / weed.height;
    const int pieces = std::clamp(static_cast<int>((weed.height - new_height) / 12), 1, 8);
    for (int piece = 1; piece <= pieces; ++piece) {
        const float part = std::lerp(cut, 1.0f, static_cast<float>(piece) / pieces);
        spawn_particle(ParticleKind::Debris, weed_point(weed, part),
                       {random(-9.0f, 9.0f), random(-24.0f, -11.0f)},
                       random(0.8f, 1.6f), piece % 2 == 0 ? "(" : ")");
    }
    if (award_points) {
        spawn_particle(ParticleKind::Feedback, weed_point(weed, cut), {0.0f, -34.0f}, 0.95f, "+2 o");
        add_points(2);
    }
    weed.height = new_height;
    weed.overgrown_seconds = 0.0f;
    return true;
}

void Ecosystem::trim_weeds(bool award_points)
{
    const float tidy_height = water_.h * 0.30f;
    bool trimmed = false;
    for (Seaweed& weed : active_weeds()) {
        if (weed.height > tidy_height) {
            trimmed |= cut_weed(weed, tidy_height / weed.height, award_points);
        }
    }
    if (trimmed) {
        ++urgent_revision_;
    }
}

void Ecosystem::index_food()
{
    food_count_ = 0;
    for (size_t i = 0; i < particle_count_; ++i) {
        const auto& particle = particles_[i];
        if (particle.kind == ParticleKind::Food && particle.food_preview == FoodPreview::None) {
            food_slots_[food_count_++] = static_cast<uint8_t>(i);
        }
    }
}

Particle* Ecosystem::nearest_food(const Fish& fish)
{
    if (fish.species == SPECIES_SEAHORSE) {
        return nullptr;
    }
    const bool ignores_normal_food = fish.species == SPECIES_JELLYFISH || fish.fullness >= kFoodNoticeFullness;
    const float perception = food_perception(water_) * fish.genes.appetite;
    float nearest = square(perception);
    Particle* result = nullptr;
    for (size_t slot = 0; slot < food_count_; ++slot) {
        auto& particle = particles_[food_slots_[slot]];
        if (particle.kind != ParticleKind::Food || particle.age >= particle.life ||
            (ignores_normal_food && !particle.gold)) {
            continue;
        }
        if (fish.species == SPECIES_CRAB && particle.position.y < floor_at(particle.position.x) - 28.0f) {
            continue;
        }
        if (clock_visible_ && fish.species != SPECIES_CRAB &&
            particle.position.y < clock_boundary(particle.position.x)) {
            continue;
        }
        const float distance = length_squared(fish.position - particle.position);
        if (distance >= nearest) {
            continue;
        }
        bool contested = false;
        bool yield_food = false;
        for (const Fish& rival : this->fish()) {
            if (&rival == &fish || rival.state != FishState::SeekFood) {
                continue;
            }
            const float rival_distance = length_squared(rival.position - particle.position);
            contested |= rival_distance < distance;
            if (rival.food_target_ == particle.food_ticket_ &&
                rival_distance < std::min(distance, square(kFoodYieldRadius))) {
                yield_food = true;
                break;
            }
        }
        if (yield_food) {
            continue;
        }
        const float score = contested ? distance * kContestedFoodPenalty : distance;
        if (score < nearest) {
            nearest = score;
            result = &particle;
        }
    }
    return result;
}

bool Ecosystem::allows_overlap(const Fish& first, const Fish& second)
{
    return first.state == FishState::Flee || second.state == FishState::Flee ||
           first.scripted_movement() || second.scripted_movement() ||
           (first.state == FishState::SeekFood && second.state == FishState::SeekFood &&
            first.food_target_ != 0 && first.food_target_ == second.food_target_);
}

void Ecosystem::space_crabs()
{
    std::array<Fish*, kMaxFish> crabs;
    size_t count = 0;
    float left = water_.x;
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.species == SPECIES_CRAB && !fish.arriving_) {
            crabs[count++] = &fish;
            left = std::max(left, crawl_left(fish_extents_[i]));
        }
    }
    if (count < 2) {
        return;
    }
    const float right = 2.0f * center(water_).x - left;
    const float gap = std::min(character_cell_.x * kBottomSpacingPerCell, (right - left) / (count - 1));
    std::sort(crabs.begin(), crabs.begin() + count, [](const Fish* a, const Fish* b) {
        return a->position.x == b->position.x ? a < b : a->position.x < b->position.x;
    });
    std::array<float, kMaxFish> forward;
    float low = left;
    for (size_t i = 0; i < count; ++i) {
        const float high = right - gap * (count - i - 1);
        forward[i] = std::max(low, std::min(crabs[i]->position.x, high));
        low = forward[i] + gap;
    }
    float high = right;
    for (size_t i = count; i-- > 0;) {
        auto& crab = *crabs[i];
        const float low_at_index = left + gap * i;
        const float backward = std::min(high, std::max(crab.position.x, low_at_index));
        high = backward - gap;
        const float x = (forward[i] + backward) * 0.5f;
        if (x != crab.position.x) {
            crab.position.x = x;
            confine(crab);
        }
    }
    for (size_t i = 1; i < count; ++i) {
        auto& a = *crabs[i - 1];
        auto& b = *crabs[i];
        if (b.position.x - a.position.x <= gap + 0.01f && a.velocity.x > 0.0f && b.velocity.x < 0.0f &&
            a.state == FishState::Special && b.state == FishState::Special) {
            a.swim_heading = kPi;
            b.swim_heading = 0.0f;
        }
    }
}

void Ecosystem::resolve_overlaps(float dt)
{
    space_crabs();
    const float rate = std::min(1.0f, dt * kOverlapReleaseRate);
    const Vec padding{character_cell_.x * (16.0f / 12.0f), character_cell_.y * (14.0f / 18.0f)};
    const Vec origin = center(water_);
    const bool round = profile_->hardware.shape == SCREEN_SHAPE_ROUND;
    const float radius_squared = square(water_.w * 0.5f);
    const auto bounds_for = [&](const Fish& fish) {
        FishBox box{fish.position, fish_half_extent(fish)};
        if (fish.species == SPECIES_GARDEN_EEL) {
            const auto layout = garden_eel_layout(fish.body_stage());
            const float scale = eel_scale();
            float top = fish.position.y;
            float bottom = fish.position.y;
            float left = fish.position.x - box.half.x;
            float right = fish.position.x + box.half.x;
            for (unsigned i = 0; i < layout.count; ++i) {
                const float reach = fish.eel_lean_[i];
                if (reach != 0.0f) {
                    const float head_x = fish.position.x + layout.offset(i) * scale + reach;
                    left = std::min(left, head_x - 13.0f * scale);
                    right = std::max(right, head_x + 13.0f * scale);
                }
                const float base = floor_at(fish.position.x + layout.offset(i) * scale);
                const float visible_height = std::max(3.0f, layout.height(i) * scale * fish.eel_extension());
                top = std::min(top, base - visible_height);
                bottom = std::max(bottom, base);
            }
            box.half.x = (right - left) * 0.5f;
            box.center.x = (right + left) * 0.5f;
            box.half.y = (bottom - top) * 0.5f;
            box.center.y = (bottom + top) * 0.5f;
        } else if (!crawls(fish)) {
            const float top = water_.y;
            if (round) {
                const float outer_x = std::abs(box.center.x - origin.x) + box.half.x;
                const float range = std::sqrt(std::max(0.0f, radius_squared - square(outer_x)));
                box.min_y = std::max(top, origin.y - range) + box.half.y;
                box.max_y = origin.y + range - box.half.y;
            } else {
                box.min_y = top + box.half.y;
                box.max_y = floor_at(box.center.x) - box.half.y;
            }
        }
        return box;
    };
    std::array<FishBox, kMaxFish> boxes;
    std::array<FishBox, kMaxFish> cores;
    const FishBox cameo_core = cameo_active_ ? collision_core(cameo_, bounds_for(cameo_)) : FishBox{};
    const bool prism_clock = prism_clock_active();
    for (size_t i = 0; i < fish_count_; ++i) {
        Fish& fish = fish_[i];
        boxes[i] = bounds_for(fish);
        cores[i] = collision_core(fish, boxes[i]);
        fish.spacing_push_ = {};
        fish.overlap_shift_ = {};
        fish.overlap_brake_ = 0.0f;
        fish.overlap_dimmed_ = cameo_active_ && significant_overlap(cores[i], cameo_core);
        const bool clock_layer = !crawls(fish) && fish.species != SPECIES_GARDEN_EEL;
        if (prism_clock) {
            const float covered = prism_clock_overlap(boxes[i].center, boxes[i].half);
            fish.clock_dimmed_ = clock_layer && (fish.clock_dimmed_ ? covered > kClockDimRelease : covered >= kClockDimEnter);
        } else {
            fish.clock_dimmed_ = clock_layer && in_clock_zone(boxes[i].center, boxes[i].half);
        }
    }

    std::array<uint8_t, kMaxFish> stacked{};
    float shared_area = 0.0f;
    float total_area = 0.0f;
    for (size_t i = 0; i < fish_count_; ++i) {
        total_area += 4.0f * cores[i].quarter_area();
        for (size_t j = i + 1; j < fish_count_; ++j) {
            const float area = overlap_area(cores[i], cores[j]);
            shared_area += area;
            if (area > 4.0f * kStackedOverlap * std::min(cores[i].quarter_area(), cores[j].quarter_area())) {
                ++stacked[i];
                ++stacked[j];
            }
        }
    }
    const float clutter = total_area > 0.0f ? shared_area / total_area : 0.0f;
    overlap_pressure_ = prism_clock ? std::clamp((clutter - 0.4f * kOverlapBudget) / kOverlapBudget, 0.0f, 1.5f) : 0.0f;
    const auto within_budget = [&](size_t i, size_t j) {
        const Fish& first = fish_[i];
        const Fish& second = fish_[j];
        if (!prism_clock || overlap_pressure_ >= kOverlapAllowanceRelease || stacked[i] >= 2 || stacked[j] >= 2 ||
            first.species != second.species || !TT_SPECIES[first.species].schooling) {
            return false;
        }
        const float alignment = first.velocity.x * second.velocity.x + first.velocity.y * second.velocity.y;
        if (alignment < kOverlapAlignment * std::sqrt(length_squared(first.velocity) * length_squared(second.velocity))) {
            return false;
        }
        const float smaller = 4.0f * std::min(cores[i].quarter_area(), cores[j].quarter_area());
        return overlap_area(cores[i], cores[j]) <= kNeighbourOverlapAllowance * smaller;
    };

    for (size_t i = 0; i < fish_count_; ++i) {
        Fish& first = fish_[i];
        const FishBox& a = cores[i];
        const bool a_eel = first.species == SPECIES_GARDEN_EEL;
        const bool a_bottom = crawls(first) || a_eel;
        const bool a_anchored = a_eel || first.anchored_seahorse();
        const bool a_crossing = first.behavior_ == Fish::Behavior::ClockCrossing;
        const bool a_jelly = first.species == SPECIES_JELLYFISH;
        for (size_t j = i + 1; j < fish_count_; ++j) {
            Fish& second = fish_[j];
            const FishBox& b = cores[j];
            const bool b_eel = second.species == SPECIES_GARDEN_EEL;
            const bool b_bottom = crawls(second) || b_eel;
            const bool b_anchored = b_eel || second.anchored_seahorse();
            const bool b_crossing = second.behavior_ == Fish::Behavior::ClockCrossing;
            const bool b_jelly = second.species == SPECIES_JELLYFISH;
            const bool jelly_pair = a_jelly != b_jelly;
            const bool a_fixed = a_anchored || (a_crossing && !jelly_pair) || (a_jelly && !b_anchored);
            const bool b_fixed = b_anchored || (b_crossing && !jelly_pair) || (b_jelly && !a_anchored);
            first.overlap_dimmed_ |= significant_overlap(a, b);
            if (allows_overlap(first, second) || (a_fixed && b_fixed)) {
                continue;
            }

            const Vec extent_sum = a.half + b.half;
            const Vec offset = a.center - b.center;
            if (a_bottom != b_bottom) {
                if (std::abs(offset.x) < extent_sum.x) {
                    const FishBox& swimmer_box = a_bottom ? b : a;
                    const FishBox& bottom_box = a_bottom ? a : b;
                    Fish& swimmer = a_bottom ? second : first;
                    if (swimmer.anchored_seahorse()) {
                        continue;
                    }
                    const float clearance = a_eel || b_eel ? 18.0f : 10.0f;
                    const float intrusion = swimmer_box.bottom() + clearance - bottom_box.top();
                    if (intrusion > 0.0f) {
                        const FishBox& swimmer_bounds = boxes[a_bottom ? j : i];
                        const float room = std::max(0.0f, swimmer_bounds.center.y - swimmer_bounds.min_y);
                        if (room >= intrusion) {
                            swimmer.spacing_push_.y -= intrusion * 2.5f;
                            swimmer.overlap_shift_.y = std::min(swimmer.overlap_shift_.y, -intrusion * rate);
                        } else {
                            const float direction = a_bottom ? -offset.x : offset.x;
                            swimmer.spacing_push_.x += std::copysign(intrusion * 2.5f, direction);
                            swimmer.overlap_shift_.x += std::copysign((extent_sum.x - std::abs(offset.x)) * rate, direction);
                        }
                    }
                }
                continue;
            }

            const Vec forecast = offset + (first.velocity - second.velocity) * kSpacingLookAhead;
            const Vec soft_reach = extent_sum * (jelly_pair ? kJellySpaceScale : 1.0f) + padding;
            if (std::abs(forecast.x) < soft_reach.x && std::abs(forecast.y) < soft_reach.y) {
                const float closeness = 1.0f - std::abs(forecast.y) / soft_reach.y;
                const float strength = jelly_pair ? std::max(closeness, kJellyAvoidFloor) : closeness;
                const float urgency = (1.0f + overlap_pressure_) * (jelly_pair ? kJellyAvoidUrgency : 1.0f);
                const Vec push{std::copysign((a_bottom ? 48.0f : 10.0f) * urgency, forecast.x == 0.0f ? -1.0f : forecast.x),
                               a_bottom ? 0.0f : std::copysign(48.0f * strength * urgency, forecast.y == 0.0f ? -1.0f : forecast.y)};
                if (!a_fixed && !a_jelly) {
                    first.spacing_push_ = first.spacing_push_ + push * (b_jelly || a.quarter_area() <= b.quarter_area() ? 1.0f : 0.25f);
                }
                if (!b_fixed && !b_jelly) {
                    second.spacing_push_ = second.spacing_push_ - push * (a_jelly || b.quarter_area() <= a.quarter_area() ? 1.0f : 0.25f);
                }
            }

            if (within_budget(i, j)) {
                continue;
            }
            const float bottom_spacing = a_bottom && b_bottom ? character_cell_.x * kBottomSpacingPerCell : 0.0f;
            const Vec reach{std::max(extent_sum.x + 4.0f, bottom_spacing), extent_sum.y + 4.0f};
            const float depth_x = reach.x - std::abs(offset.x);
            const float depth_y = reach.y - std::abs(offset.y);
            if (depth_x <= 0.0f || depth_y <= 0.0f) {
                continue;
            }
            const bool a_above = offset.y <= 0.0f;
            const auto& a_bounds = boxes[i];
            const auto& b_bounds = boxes[j];
            const float a_room = a_fixed ? 0.0f : (a_above ? a_bounds.center.y - a_bounds.min_y
                                                           : a_bounds.max_y - a_bounds.center.y);
            const float b_room = b_fixed ? 0.0f : (a_above ? b_bounds.max_y - b_bounds.center.y
                                                           : b_bounds.center.y - b_bounds.min_y);
            const float vertical_cost = depth_y / reach.y;
            const float horizontal_cost = depth_x / reach.x;
            const bool enough_vertical_room = a_room + b_room >= depth_y + 8.0f &&
                                             (a_fixed || a_room > 6.0f) && (b_fixed || b_room > 6.0f);
            const bool a_pushed_right = offset.x > 0.0f;
            const bool would_brake = (!a_fixed && limits_backward_motion(first) && first.facing_right != a_pushed_right) ||
                                     (!b_fixed && limits_backward_motion(second) && second.facing_right == a_pushed_right);
            const float a_available = std::max(0.0f, a_room);
            const float b_available = std::max(0.0f, b_room);
            const float available_room = a_available + b_available;
            if (!a_bottom && ((would_brake && available_room > 0.0f) ||
                              (enough_vertical_room && vertical_cost < horizontal_cost))) {
                const float desired = std::min(depth_y * rate, available_room);
                const float a_shift = std::clamp(desired * 0.5f, std::max(0.0f, desired - b_available),
                                                std::min(desired, a_available));
                const float direction = a_above ? -1.0f : 1.0f;
                first.overlap_shift_.y += a_shift * direction;
                second.overlap_shift_.y -= (desired - a_shift) * direction;
                if (would_brake) {
                    first.spacing_push_.y += direction * a_shift / dt;
                    second.spacing_push_.y -= direction * (desired - a_shift) / dt;
                }
                continue;
            }
            const Vec shift{std::copysign(depth_x * rate, offset.x == 0.0f ? -1.0f : offset.x), 0.0f};
            if (!a_fixed) {
                first.overlap_shift_ = first.overlap_shift_ + shift * (b_fixed ? 1.0f : 0.5f);
            }
            if (!b_fixed) {
                second.overlap_shift_ = second.overlap_shift_ - shift * (a_fixed ? 1.0f : 0.5f);
            }
        }
    }

    const float shift_limit = kOverlapShiftSpeedLimit * dt;
    const float dim_step = dt * kOverlapDim / kDimFadeSeconds;
    for (size_t i = 0; i < fish_count_; ++i) {
        Fish& fish = fish_[i];
        const float clock_dim = fish.behavior_ == Fish::Behavior::ClockCrossing ? kClockCrossingDim
                                : prism_clock                                   ? kPrismClockDim
                                                                                : kOverlapDim;
        const float dim_target = fish.clock_dimmed_ ? clock_dim : fish.overlap_dimmed_ ? kOverlapDim : 0.0f;
        fish.dim_level_ += std::clamp(dim_target - fish.dim_level_, -dim_step, dim_step);
        Vec& shift = fish.overlap_shift_;
        if (limits_backward_motion(fish)) {
            const float side = fish.facing_right ? 1.0f : -1.0f;
            if (shift.x * side < 0.0f) {
                fish.overlap_brake_ = -shift.x * side / dt;
                shift.x = 0.0f;
            }
        }
        const float length = std::sqrt(length_squared(shift));
        if (length > shift_limit) {
            shift = shift * (shift_limit / length);
        }
    }
}

Ecosystem::School Ecosystem::school_of(size_t index) const
{
    const Fish& fish = fish_[index];
    const float radius = school_radius() * 1.4f;
    const bool prism_clock = prism_clock_active();
    School school{};
    school.guide = index;
    school.clock_clearance = water_.y;
    for (size_t other_index = 0; other_index < fish_count_; ++other_index) {
        const Fish& other = fish_[other_index];
        if (other_index == index || other.species != fish.species || other.state == FishState::Flee ||
            other.state == FishState::Orbit || other.away_from_school() ||
            length_squared(other.position - fish.position) > square(radius)) {
            continue;
        }
        school.centroid = school.centroid + other.position;
        if (!other.arriving_) {
            school.guide = std::min(school.guide, other_index);
        }
        ++school.members;
        if (school.wall_side == 0.0f && other.wall_contact) {
            const bool faces_right = other.target_facing_right();
            school.wall_side = faces_right ? 1.0f : -1.0f;
        }
        if (prism_clock) {
            school.clock_clearance = std::max(school.clock_clearance, clock_clearance(other, fish_extents_[other_index]).y);
        }
    }
    if (school.members > 0) {
        school.centroid = school.centroid * (1.0f / static_cast<float>(school.members));
    }
    return school;
}

void Ecosystem::schedule_school_break(float dt)
{
    school_break_timer_ -= dt;
    if (school_break_timer_ > 0.0f) {
        return;
    }
    school_break_timer_ = 1.0f;
    if (food_count_ != 0) {
        return;
    }

    std::array<size_t, kMaxFish> candidates{};
    size_t count = 0;
    for (size_t i = 0; i < fish_count_; ++i) {
        const auto& fish = fish_[i];
        if (fish.away_from_school()) {
            return;
        }
        if (TT_SPECIES[fish.species].schooling && fish.state == FishState::Wander &&
            fish.behavior_ == Fish::Behavior::None && fish.startle_delay < 0.0f && !fish.arriving_ &&
            school_of(i).members >= 2) {
            candidates[count++] = i;
        }
    }
    if (count == 0) {
        return;
    }

    const size_t index = candidates[random_u32() % count];
    auto& fish = fish_[index];
    const Vec extent = fish_extents_[index];
    const auto plants = weeds();
    if (random(0.0f, 1.0f) < 0.6f) {
        float nearest = std::numeric_limits<float>::infinity();
        for (const auto& plant : plants) {
            const float offset = fish.position.x < plant.base.x ? -extent.x : extent.x;
            const Vec anchor = weed_point(plant, 0.65f) + Vec{offset, 0.0f};
            const float distance = length_squared(anchor - fish.position);
            if (distance < nearest && fits_water(anchor, extent)) {
                nearest = distance;
                fish.behavior_ = Fish::Behavior::SchoolPeck;
                fish.maneuver_target_ = anchor;
            }
        }
    }
    if (fish.behavior_ == Fish::Behavior::None) {
        const float travel = water_.w * random(0.15f, 0.33f);
        const float toward = random_u32() & 1u ? travel : -travel;
        Vec target{std::clamp(fish.position.x + toward, water_.x + extent.x, water_.x + water_.w - extent.x),
                   water_.y + water_.h * random(0.55f, 0.75f)};
        if (!fits_water(target, extent)) {
            target.x = center(water_).x;
        }
        fish.behavior_ = Fish::Behavior::SchoolRoam;
        fish.maneuver_target_ = target;
    }
    fish.behavior_age_ = 0.0f;
    fish.school_break_duration_ = random(8.0f, 15.0f);
    school_break_timer_ = random(kSchoolBreakMinInterval, kSchoolBreakMaxInterval);
}

bool Ecosystem::tick_school_break(Fish& fish, float base_speed, float dt)
{
    if (fish.state != FishState::Wander || fish.startle_delay >= 0.0f || food_count_ != 0 ||
        fish.behavior_age_ >= fish.school_break_duration_) {
        finish_behavior(fish);
        return false;
    }
    Vec target = fish.maneuver_target_;
    if (fish.behavior_ == Fish::Behavior::SchoolPeck &&
        length_squared(target - fish.position) < square(14.0f)) {
        target.x += 3.0f * std::sin(fish.behavior_age_ * 5.0f);
        fish.peck_time_ -= dt;
        if (fish.peck_time_ <= 0.0f) {
            const float side = fish.facing_right ? 1.0f : -1.0f;
            const Vec mouth = fish.position + Vec{side * fish_half_extent(fish).x, -3.0f};
            spawn_particle(ParticleKind::Bubble, mouth, {0.0f, -20.0f}, 4.0f, "°");
            fish.peck_time_ = 1.8f;
        }
    }
    const float speed = base_speed * 0.7f;
    fish.position = fish.position + fish.overlap_shift_;
    fish.velocity = limit_speed(fish.velocity, speed);
    drive_script(fish, limit_speed((target - fish.position) * 1.4f + fish.spacing_push_, speed), dt, 2.0f);
    return true;
}

Vec Ecosystem::fish_half_extent(const Fish& fish) const
{
    const auto& definition = TT_SPECIES[fish.species];
    const auto body = fish.body_stage();
    if (fish.species == SPECIES_GARDEN_EEL) {
        const auto layout = garden_eel_layout(body);
        const float width = definition.art_half_width - kGardenEelSpacingPx - layout.offset(0);
        const float height = definition.art_half_height * layout.height(layout.count / 2) / kGardenEelTallHeightPx;
        return {width * eel_scale(), height * eel_scale()};
    }
    float width_units = definition.art_half_width;
    if (fish.species == SPECIES_SILVERFISH) {
        width_units -= 0.4f * (kAdultBodyStage - body);
    } else if (fish.species == SPECIES_NEON_TETRA && body < kAdultBodyStage) {
        width_units -= 0.4f;
    }
    const float scale = character_cell_.x * fish.body_scale();
    const float width = width_units * scale;
    const float height = (fish.special_pose() && fish.species == SPECIES_PUFFER ? definition.art_half_width
                                                                                 : definition.art_half_height) * scale;
    const float cosine = std::abs(std::cos(fish.pitch));
    const float sine = std::abs(std::sin(fish.pitch));
    return {width * cosine + height * sine, width * sine + height * cosine};
}

float Ecosystem::clock_boundary(float x, float half_width) const
{
    if (!clock_visible_) {
        return water_.y;
    }
    if (prism_clock_) {
        const Rect& band = *prism_clock_;
        const float ceiling = std::max(water_.y, band.y + band.h + kPrismClockGap);
        if (prism_clock_flat()) {
            return ceiling;
        }
        const float ramp = std::max(kPrismClockRamp, band.h);
        const float offset = std::max(0.0f, std::abs(x - center(band).x) - half_width - band.w * 0.5f);
        return std::lerp(water_.y, ceiling, smoothstep(1.0f - offset / ramp));
    }
    if (profile_->scene.has_wide_aquascape) {
        const float offset = std::max(0.0f, std::abs(x - center(viewport_).x) - half_width) / viewport_.w;
        const float horizontal = std::clamp((0.23f - offset) / 0.065f, 0.0f, 1.0f);
        const float clock_bottom = viewport_.y + viewport_.h * 0.40f;
        return std::lerp(water_.y, clock_bottom, horizontal);
    }
    const float relative_bottom = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? 0.34f : 0.30f;
    return viewport_.y + viewport_.h * relative_bottom;
}

bool Ecosystem::in_clock_zone(Vec center, Vec extents) const
{
    if (prism_clock_active()) {
        return prism_clock_overlap(center, extents) > kClockDimRelease;
    }
    return clock_visible_ && center.y - extents.y < clock_boundary(center.x, extents.x);
}

bool Ecosystem::prism_clock_flat() const
{
    const Rect& band = *prism_clock_;
    const float ramp = std::max(kPrismClockRamp, band.h);
    float water_width = water_.w;
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        const float rise = band.y + band.h - center(water_).y;
        water_width = 2.0f * std::sqrt(std::max(0.0f, square(water_.w * 0.5f) - square(rise)));
    }
    return band.w + 2.0f * ramp >= kPrismFlatCoverage * water_width;
}

float Ecosystem::prism_clock_overlap(Vec middle, Vec extents) const
{
    const Rect& band = *prism_clock_;
    const float area = 4.0f * extents.x * extents.y;
    const float width = std::min(middle.x + extents.x, band.x + band.w + 2.0f) -
                        std::max(middle.x - extents.x, band.x - 2.0f);
    const float height = std::min(middle.y + extents.y, band.y + band.h + 2.0f) -
                         std::max(middle.y - extents.y, band.y - 2.0f);
    return width > 0.0f && height > 0.0f && area > 0.0f ? width * height / area : 0.0f;
}

Ecosystem::ClockClearance Ecosystem::clock_clearance(const Fish& fish, Vec extents) const
{
    float boundary = water_.y;
    for (const float ahead : {0.0f, kClockLookAheadNear, kClockLookAheadFar}) {
        boundary = std::max(boundary, clock_boundary(fish.position.x + fish.velocity.x * ahead, extents.x));
    }
    return {boundary + extents.y + kClockClearanceGap, boundary > water_.y + 0.5f};
}

float Ecosystem::school_radius() const
{
    return std::clamp(water_.w * 0.35f, 60.0f, 190.0f);
}

void Ecosystem::schedule_clock_crossing(float dt)
{
    if (!prism_clock_active() || night()) {
        return;
    }
    clock_crossing_timer_ -= dt;
    if (clock_crossing_timer_ > 0.0f) {
        return;
    }
    const float scale = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? kRoundClockCrossingIntervalScale : 1.0f;
    clock_crossing_timer_ = random(kClockCrossingIntervalMin, kClockCrossingIntervalMax) * scale;
    start_clock_crossing();
}

float Ecosystem::clock_crossing_reach(float y, float half_width) const
{
    const Vec middle = center(water_);
    const float radius = water_.w * 0.5f;
    const float wall = profile_->hardware.shape == SCREEN_SHAPE_ROUND
                           ? std::sqrt(std::max(0.0f, square(radius) - square(y - middle.y)))
                           : radius;
    const float limit = std::max(0.0f, wall - kClockCrossingWallMargin - half_width);
    return std::min(prism_clock_->w * 0.5f + half_width + 6.0f, limit);
}

bool Ecosystem::start_clock_crossing()
{
    for (size_t i = 0; i < fish_count_; ++i) {
        if (fish_[i].behavior_ == Fish::Behavior::ClockCrossing) {
            return false;
        }
    }
    const Rect& band = *prism_clock_;
    const float middle_x = center(band).x;
    const float lane_y = band.y + band.h * (0.5f + random(-kClockCrossingLaneJitter, kClockCrossingLaneJitter));
    const auto eligible = [&](const Fish& fish) {
        return fish.state == FishState::Wander && fish.behavior_ == Fish::Behavior::None && crosses_clock(fish.species);
    };
    const auto cost = [&](size_t index) {
        const Fish& fish = fish_[index];
        const float reach = clock_crossing_reach(lane_y, fish_extents_[index].x);
        return std::abs(fish.position.y - lane_y) + 0.5f * std::abs(std::abs(fish.position.x - middle_x) - reach);
    };
    std::array<size_t, kClockCrossingCandidates> candidates{};
    size_t candidate_count = 0;
    for (size_t i = 0; i < fish_count_; ++i) {
        if (!eligible(fish_[i])) {
            continue;
        }
        size_t slot = std::min(candidate_count, kClockCrossingCandidates);
        while (slot > 0 && cost(i) < cost(candidates[slot - 1])) {
            if (slot < kClockCrossingCandidates) {
                candidates[slot] = candidates[slot - 1];
            }
            --slot;
        }
        if (slot < kClockCrossingCandidates) {
            candidates[slot] = i;
            candidate_count = std::min(candidate_count + 1, kClockCrossingCandidates);
        }
    }
    if (candidate_count == 0) {
        return false;
    }
    const size_t leader_index = candidates[random_u32() % candidate_count];
    const Fish& leader = fish_[leader_index];
    const float side = leader.position.x < middle_x ? 1.0f : -1.0f;
    const auto enlist = [&](size_t index, float offset) {
        Fish& fish = fish_[index];
        const Vec extents = fish_extents_[index];
        const float y = std::max(water_.y + extents.y + kClockClearanceGap,
                                 std::min(lane_y + offset, band.y + band.h - kClockClearanceGap));
        const float reach = clock_crossing_reach(y, extents.x);
        fish.behavior_ = Fish::Behavior::ClockCrossing;
        fish.behavior_age_ = 0.0f;
        fish.clock_crossing_passage_ = false;
        fish.maneuver_target_ = {middle_x - side * reach, y};
        fish.clock_crossing_exit_x_ = middle_x + side * std::max(0.0f, reach - 8.0f);
    };
    enlist(leader_index, 0.0f);
    if (!TT_SPECIES[leader.species].schooling) {
        return true;
    }
    size_t group = 1;
    for (size_t i = 0; i < fish_count_ && group < kClockCrossingGroup; ++i) {
        const Fish& fish = fish_[i];
        if (i == leader_index || fish.species != leader.species || !eligible(fish) ||
            length_squared(fish.position - leader.position) > square(school_radius()) ||
            random(0.0f, 1.0f) >= kClockCrossingFollowChance) {
            continue;
        }
        const float row = std::ceil(static_cast<float>(group) * 0.5f) * (group % 2 ? 1.0f : -1.0f);
        enlist(i, row * fish_extents_[i].y * 1.6f);
        ++group;
    }
    return true;
}

bool Ecosystem::tick_clock_crossing(Fish& fish, float base_speed, float dt)
{
    const Vec lane = fish.maneuver_target_;
    const float side = fish.clock_crossing_exit_x_ > lane.x ? 1.0f : -1.0f;
    if (!fish.clock_crossing_passage_ && std::abs(fish.position.y - lane.y) < kClockCrossingLaneTolerance &&
        side * (fish.position.x - lane.x) > -kClockCrossingEntryTolerance) {
        fish.clock_crossing_passage_ = true;
    }
    const bool finished = fish.clock_crossing_passage_
                              ? side * (fish.position.x - fish.clock_crossing_exit_x_) >= 0.0f ||
                                    fish.behavior_age_ > kClockCrossingLimitSeconds
                              : fish.behavior_age_ > kClockCrossingApproachSeconds;
    if (finished || !prism_clock_active() || fish.state != FishState::Wander || nearest_food(fish)) {
        if (fish.clock_crossing_passage_) {
            fish.swim_heading = side > 0.0f ? 0.0f : kPi;
        }
        finish_behavior(fish);
        return false;
    }
    const Vec toward = lane - fish.position;
    const Vec desired = fish.clock_crossing_passage_
        ? Vec{side * base_speed * kClockCrossingSpeed, toward.y * kClockCrossingSteer}
        : Vec{std::clamp(toward.x * kClockCrossingSteer, -base_speed, base_speed),
              std::clamp(toward.y * kClockCrossingSteer, -0.8f * base_speed, 0.8f * base_speed)};
    fish.position = fish.position + fish.overlap_shift_;
    drive_script(fish, desired + fish.spacing_push_, dt, 2.6f);
    return true;
}

float Ecosystem::crawl_left(Vec extents) const
{
    return profile_->hardware.shape == SCREEN_SHAPE_ROUND ? center(water_).x - water_.w * 0.39f + extents.x
                                               : water_.x + extents.x;
}

float Ecosystem::crawl_right(Vec extents) const
{
    return 2.0f * center(water_).x - crawl_left(extents);
}

Vec Ecosystem::steer_fish(Fish& fish, Vec desired, float base_speed, float dt) const
{
    const Vec extents = fish_half_extent(fish);
    const float speed = std::max(base_speed, std::sqrt(length_squared(desired)));
    const float range = profile_->scene.has_wide_aquascape ? 24.0f : 32.0f;
    const float turn_bias = fish.wall_turn_side;
    const bool crawling = fish.species == SPECIES_CRAB;
    bool turning = false;
    if (crawling || profile_->hardware.shape == SCREEN_SHAPE_RECT) {
        turning |= steer_from_wall(desired, {1, 0}, fish.position.x - crawl_left(extents),
                                   range, speed, turn_bias, !crawling);
        turning |= steer_from_wall(desired, {-1, 0}, crawl_right(extents) - fish.position.x,
                                   range, speed, turn_bias, !crawling);
    } else {
        const Vec offset = fish.position - center(water_);
        const float distance = std::sqrt(length_squared(offset));
        if (distance > 0.001f) {
            const Vec normal = offset * (1.0f / distance);
            const float screen_radius = std::min(viewport_.w, viewport_.h) * 0.5f;
            const float safe_radius = screen_radius - 44.0f * viewport_.w / profile_->ui.ref_width;
            const float outer = std::min(round_fish_radius(extents, normal, water_.w * 0.5f),
                                         safe_radius + range * 0.6f);
            turning |= steer_from_wall(desired, normal * -1.0f, outer - distance, range,
                                       speed, turn_bias, true);
        }
    }
    if (!crawling && profile_->hardware.shape == SCREEN_SHAPE_RECT) {
        const float top = water_.y + extents.y;
        turning |= steer_from_wall(desired, {0, 1}, fish.position.y - top,
                                   range, speed, turn_bias, true);
    }
    if (!crawling && in_clock_zone(fish.position, extents)) {
        fish.clock_zone_time_ += dt;
        desired.y += fish.clock_zone_time_ > kClockZoneLingerSeconds ? kClockZoneLateSink : kClockZoneSink;
    } else {
        fish.clock_zone_time_ = std::max(0.0f, fish.clock_zone_time_ - dt);
    }
    if (!crawling && profile_->hardware.shape == SCREEN_SHAPE_RECT) {
        const float bottom = floor_at(fish.position.x) - extents.y;
        turning |= steer_from_wall(desired, {0, -1}, bottom - fish.position.y,
                                   range, speed, turn_bias, true);
    }
    if (crawling) {
        desired.y = 0.0f;
    }
    fish.wall_contact = turning;
    if (turning && length_squared(desired) > 1.0f) {
        const float heading = std::atan2(desired.y, desired.x);
        if (crawling) {
            fish.swim_heading = heading;
        } else {
            const float angle = std::remainder(heading - fish.swim_heading, 2.0f * kPi);
            fish.swim_heading += angle * std::min(1.0f, dt * 4.5f);
        }
    }
    const float desired_speed = std::sqrt(length_squared(desired));
    return desired_speed > speed ? desired * (speed / desired_speed) : desired;
}

void Ecosystem::confine(Fish& fish) const
{
    if (fish.species == SPECIES_GARDEN_EEL) {
        const Vec colony{TT_SPECIES[SPECIES_GARDEN_EEL].art_half_width * eel_scale(), 0.0f};
        fish.position.x = std::clamp(fish.position.x, crawl_left(colony), crawl_right(colony));
        fish.position.y = floor_at(fish.position.x);
        return;
    }
    const Vec extents = fish_half_extent(fish);
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        confine_round(fish, extents);
        return;
    }
    const float left = water_.x + extents.x;
    const float right = water_.x + water_.w - extents.x;
    const float top = water_.y + extents.y;
    const float bottom = floor_at(fish.position.x) - extents.y;
    const bool bottom_crawler = fish.species == SPECIES_CRAB;

    auto clamp_edge = [&](float& coordinate, float& speed, float minimum, float maximum,
                          EdgeSide near_edge, EdgeSide far_edge) {
        if (coordinate < minimum || coordinate > maximum) {
            const bool near = coordinate < minimum;
            if (on_fish_boundary_exit) {
                on_fish_boundary_exit(&fish, near ? near_edge : far_edge);
            }
            coordinate = near ? minimum : maximum;
            speed = near ? std::max(0.0f, speed) : std::min(0.0f, speed);
        }
    };
    clamp_edge(fish.position.x, fish.velocity.x, left, right, EdgeSide::Left, EdgeSide::Right);
    if (bottom_crawler) {
        fish.position.y = bottom;
        fish.velocity.y = 0;
    } else {
        clamp_edge(fish.position.y, fish.velocity.y, top, bottom, EdgeSide::Top, EdgeSide::Bottom);
    }
}

void Ecosystem::confine_round(Fish& fish, Vec extents) const
{
    const Vec origin = center(water_);
    const Vec offset = fish.position - origin;
    const float radius = water_.w * 0.5f;
    if (fish.species == SPECIES_CRAB) {
        const float max_x = crawl_right(extents) - origin.x;
        const float x = std::clamp(offset.x, -max_x, max_x);
        if (x != offset.x) {
            if (on_fish_boundary_exit) {
                on_fish_boundary_exit(&fish, x < 0.0f ? EdgeSide::Left : EdgeSide::Right);
            }
            fish.velocity.x = x < 0.0f ? std::max(0.0f, fish.velocity.x) : std::min(0.0f, fish.velocity.x);
        }
        const float outer_x = std::abs(x) + extents.x;
        const float bottom = std::sqrt(square(radius) - square(outer_x));
        fish.position = {origin.x + x, origin.y + bottom - extents.y};
        fish.velocity.y = 0.0f;
        return;
    }

    if (square(std::abs(offset.x) + extents.x) + square(std::abs(offset.y) + extents.y) <= square(radius)) {
        return;
    }
    const Vec normal = unit(offset);
    const float safe_radius = round_fish_radius(extents, normal, radius);
    if (on_fish_boundary_exit) {
        const EdgeSide horizontal = offset.x < 0.0f ? EdgeSide::Left : EdgeSide::Right;
        const EdgeSide vertical = offset.y < 0.0f ? EdgeSide::Top : EdgeSide::Bottom;
        on_fish_boundary_exit(&fish, std::abs(offset.x) >= std::abs(offset.y) ? horizontal : vertical);
    }
    fish.position = origin + normal * safe_radius;
    const float outward_speed = std::max(0.0f, dot(fish.velocity, normal));
    fish.velocity = fish.velocity - normal * outward_speed;
}

void Ecosystem::advance_stroke(Fish& fish, float dt)
{
    const auto stroke = stroke_profile(TT_SPECIES[fish.species].motion);
    fish.stroke_phase += dt * temperament(fish).vigor / fish.stroke_period;
    if (fish.stroke_phase >= 1.0f) {
        fish.stroke_phase = std::fmod(fish.stroke_phase, 1.0f);
        fish.stroke_period = random(stroke.period_min, stroke.period_max);
    }
    fish.thrust = stroke_thrust(fish.stroke_phase, stroke.duty);
}

float Ecosystem::food_reaction_delay(const Fish& fish, const Particle& food) const
{
    const Vec offset = food.position - fish.position;
    const float closeness = std::min(1.0f, std::sqrt(length_squared(offset)) / food_perception(water_));
    const bool behind = (offset.x > 0.0f) != fish.facing_right;
    return (0.18f + 0.55f * closeness) * (behind ? 1.6f : 1.0f) * temperament(fish).reaction /
           fish.genes.appetite;
}

void Ecosystem::update_turn(Fish& fish, Vec desired, float base_speed, float dt,
                            bool following_school, bool school_wall)
{
    fish.turn_age += dt;
    if (fish.turn_duration > 0.0f) {
        if (fish.turn_age >= fish.turn_duration * 0.5f) {
            fish.facing_right = fish.turn_to_right;
        }
        fish.reverse_heading_age_ = 0.0f;
        if (fish.turn_age >= fish.turn_duration) {
            fish.turn_age = 0.0f;
            fish.turn_duration = 0.0f;
        }
        return;
    }
    const bool urgent = fish.state == FishState::Flee || fish.state == FishState::SeekFood || fish.state == FishState::Orbit;
    const bool cruising = !crawls(fish) && fish.species != SPECIES_SUBMARINE;
    const bool small = TT_SPECIES[fish.species].schooling || fish.species == SPECIES_SEAHORSE;
    const float cooldown = !cruising ? 0.7f : small ? kSmallFishTurnCooldown : kLargeFishTurnCooldown;
    const bool wall_turn = fish.wall_contact || school_wall;
    bool want_right = fish.facing_right;
    if (std::abs(desired.x) > base_speed * 0.25f) {
        want_right = desired.x > 0.0f;
    } else if ((!cruising || urgent || wall_turn) && std::abs(fish.velocity.x) > 2.0f) {
        want_right = fish.velocity.x > 0.0f;
    }
    if (want_right == fish.facing_right) {
        fish.reverse_heading_age_ = 0.0f;
        return;
    }
    fish.reverse_heading_age_ += dt;
    const float cruise_hold = following_school ? kSchoolFollowerCruiseHold
                            : small ? kSmallFishCruiseHold : kLargeFishCruiseHold;
    if (!urgent && (fish.turn_age < cooldown ||
                    (cruising && !wall_turn &&
                     (fish.reverse_heading_age_ < kReverseHeadingHold || fish.turn_age < cruise_hold)))) {
        return;
    }
    const float speed_ratio = std::clamp(std::sqrt(length_squared(fish.velocity)) / (base_speed * 2.0f),
                                         0.0f, 1.0f);
    fish.turn_to_right = want_right;
    fish.turn_age = 0.0f;
    fish.stroke_phase = 0.0f;
    fish.turn_duration = fish.state == FishState::Flee ? 0.12f : std::lerp(0.36f, 0.22f, speed_ratio);
}

const char* Ecosystem::next_monologue()
{
    size_t index = random_u32() % (TT_MONOLOGUE_ASCII_COUNT - 1);
    if (index >= last_monologue_) {
        ++index;
    }
    last_monologue_ = index;
    return TT_FISH_MONOLOGUES_ASCII[index];
}

size_t Ecosystem::nearest_weed(const Fish& fish, float radius) const
{
    const auto plants = weeds();
    unsigned occupied = 0;
    for (const Fish& resident : this->fish()) {
        if (&resident != &fish && resident.state == FishState::RestAtWeed && resident.rest_weed < plants.size()) {
            occupied |= 1u << resident.rest_weed;
        }
    }
    size_t nearest = kMaxWeeds;
    float closest = square(radius);
    for (size_t i = 0; i < plants.size(); ++i) {
        if ((occupied & (1u << i)) != 0 ||
            (fish.species != SPECIES_SEAHORSE && plants[i].height <= 60.0f)) {
            continue;
        }
        const bool seahorse = fish.species == SPECIES_SEAHORSE;
        Vec anchor = weed_point(plants[i], seahorse ? 0.45f : 0.55f);
        if (seahorse) {
            anchor = anchor + Vec{16.0f, -4.0f};
            if (!fits_water(anchor, fish_half_extent(fish) + Vec{3.0f, 3.0f})) {
                continue;
            }
        }
        const float distance = length_squared(anchor - fish.position);
        if (distance < closest) {
            nearest = i;
            closest = distance;
        }
    }
    return nearest;
}

void Ecosystem::tick_garden_eel(Fish& eel, float dt)
{
    eel.animation_time = std::fmod(eel.animation_time + dt, 2000.0f);
    eel.fullness = std::max(0.0f, eel.fullness - dt * 0.0625f);
    eel.eel_hold_time_ = std::max(0.0f, eel.eel_hold_time_ - dt);
    for (size_t i = 0; i < fish_count_; ++i) {
        const auto& fish = fish_[i];
        const auto& species = TT_SPECIES[fish.species];
        if (fish.species != SPECIES_GARDEN_EEL && !crawls(fish) && !species.schooling &&
            fish_extents_[i].x > 26.0f && std::abs(eel.position.x - fish.position.x) < 36.0f &&
            fish.position.y > eel.position.y - 110.0f) {
            eel.eel_hold_time_ = std::max(eel.eel_hold_time_, kEelOverheadSeconds);
        }
    }
    const bool hiding = eel.eel_hold_time_ > 0.0f;
    const float target = hiding ? 0.0f : 1.0f;
    const float rate = hiding ? 9.0f : 1.4f;
    eel.eel_extension_ = std::lerp(eel.eel_extension_, target, -std::expm1(-rate * dt));
}

Vec Ecosystem::garden_eel_head(const Fish& eel, GardenEelLayout layout, unsigned hole) const
{
    const float scale = eel_scale();
    const float x = eel.position.x + layout.offset(hole) * scale;
    const float length = layout.height(hole) * eel.eel_extension_ * scale;
    const float head_room = profile_->scene.has_wide_aquascape ? 7.0f * scale + profile_->scene.char_h * 0.5f : 0.0f;
    const float spine_height = std::max(0.0f, length - head_room * eel.eel_extension_);
    const float phase = eel.animation_time * 1.3f + eel.art_seed() + hole * 1.7f;
    const float sway = 6.0f * std::sin(phase - 2.2f) * eel.eel_extension_ * scale;
    return {x + sway, floor_at(x) - 8.0f * scale - spine_height};
}

void Ecosystem::feed_garden_eel(Fish& eel, float dt)
{
    const auto layout = garden_eel_layout(eel.body_stage());
    const float extension = eel.eel_extension_ * eel_scale();
    const float smoothing = std::min(1.0f, dt * 5.0f);
    std::array<Particle*, 3> targets{};
    std::array<Vec, 3> heads{};
    std::array<float, 3> distances{};
    distances.fill(std::numeric_limits<float>::infinity());
    const auto hungry_for = [&](const Particle& food) {
        return food.gold ? eel.fullness <= 1.55f : eel.fullness < kFoodNoticeFullness;
    };
    if (food_count_ > 0 && eel.fullness <= 1.55f) {
        for (unsigned i = 0; i < layout.count; ++i) {
            heads[i] = garden_eel_head(eel, layout, i);
        }
        for (size_t slot = 0; slot < food_count_; ++slot) {
            auto& food = particles_[food_slots_[slot]];
            if (food.kind != ParticleKind::Food || food.age >= food.life || !hungry_for(food)) {
                continue;
            }
            unsigned closest = layout.count;
            float best = std::numeric_limits<float>::infinity();
            for (unsigned i = 0; i < layout.count; ++i) {
                if (layout.height(i) * extension < 3.0f) {
                    continue;
                }
                const Vec toward = food.position - heads[i];
                const Vec offset = toward - Vec{eel.eel_lean_[i], 0.0f};
                const float distance = length_squared(offset);
                const float root = eel.position.x + layout.offset(i) * eel_scale();
                const bool can_lean = std::abs(food.position.x - root) <= 60.0f &&
                                      toward.y >= -30.0f && toward.y <= 0.0f;
                if ((can_lean || distance <= square(12.0f)) && distance < best) {
                    closest = i;
                    best = distance;
                }
            }
            if (closest < layout.count && best < distances[closest]) {
                targets[closest] = &food;
                distances[closest] = best;
            }
        }
    }

    for (unsigned i = 0; i < eel.eel_lean_.size(); ++i) {
        auto* target = targets[i];
        if (target && (target->kind != ParticleKind::Food || target->age >= target->life ||
                       !hungry_for(*target))) {
            target = nullptr;
        }
        float reach = target ? std::clamp(target->position.x - heads[i].x, -28.0f, 28.0f) : 0.0f;
        if (target && profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
            const Vec middle = center(water_);
            const float y = std::abs(heads[i].y - middle.y) + character_cell_.y * 0.5f;
            const float half_width = std::max(0.0f, std::sqrt(std::max(0.0f, square(water_.w * 0.5f) - square(y))) -
                                                     character_cell_.x * 0.5f);
            reach = std::clamp(reach, std::min(0.0f, middle.x - half_width - heads[i].x),
                                     std::max(0.0f, middle.x + half_width - heads[i].x));
        }
        eel.eel_lean_[i] = std::lerp(eel.eel_lean_[i], reach, smoothing);
        if (target) {
            const Vec mouth = heads[i] + Vec{eel.eel_lean_[i], 0.0f};
            if (length_squared(target->position - mouth) <= square(12.0f)) {
                eat(eel, *target, mouth);
            }
        }
    }
}
void Ecosystem::eat(Fish& fish, Particle& food, Vec mouth)
{
    food.age = food.life;
    fish.feed_count = saturating_add(fish.feed_count, 1);
    if (food.gold) {
        seconds_since_feed_ = 0;
    } else {
        today_feed_count_ = saturating_add(today_feed_count_, 1);
    }
    fish.fullness += 0.44f;
    add_points(1);
    spawn_particle(ParticleKind::MealBubble, mouth, {0.0f, -18.0f}, 1.2f, "°");
}

void Ecosystem::finish_behavior(Fish& fish)
{
    if (fish.behavior_ == Fish::Behavior::MantaFlip) {
        fish.pitch = std::remainder(fish.pitch, 2.0f * kPi);
    }
    fish.behavior_ = Fish::Behavior::None;
    fish.behavior_age_ = 0.0f;
    fish.behavior_partner_ = UINT8_MAX;
    fish.peck_time_ = 0.0f;
    fish.breath_bubbles_ = 0;
    fish.clock_crossing_passage_ = false;
}

bool Ecosystem::limits_backward_motion(const Fish& fish)
{
    return TT_SPECIES[fish.species].directional && fish.species != SPECIES_CRAB && fish.turn_duration == 0.0f &&
           fish.state != FishState::Flee && fish.state != FishState::Orbit;
}

void Ecosystem::constrain_horizontal_velocity(Fish& fish)
{
    if (limits_backward_motion(fish)) {
        const float side = fish.facing_right ? 1.0f : -1.0f;
        const float forward_speed = side * fish.velocity.x;
        fish.velocity.x = side * (fish.overlap_brake_ > 0.0f ? std::max(0.0f, forward_speed - fish.overlap_brake_)
                                                          : std::max(forward_speed, -kBackwardDrift));
    }
}

void Ecosystem::drive_script(Fish& fish, Vec desired, float dt, float response, bool turn)
{
    if (turn) {
        update_turn(fish, desired, TT_SPECIES[fish.species].base_speed_px, dt);
    }
    fish.velocity = fish.velocity + (desired - fish.velocity) * std::min(1.0f, dt * response);
    constrain_horizontal_velocity(fish);
    fish.position = fish.position + fish.velocity * dt;
    smooth_pitch(fish, dt);
    fish.tail_time = std::fmod(fish.tail_time + dt * (1.0f + std::min(2.4f, std::sqrt(length_squared(fish.velocity)) / 20.0f)), 2.0f);
    confine(fish);
}

bool Ecosystem::fits_water(Vec point, Vec extents) const
{
    const Vec middle = center(water_);
    if (point.y - extents.y < clock_boundary(point.x, extents.x)) {
        return false;
    }
    if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
        const Vec offset{std::abs(point.x - middle.x) + extents.x, std::abs(point.y - middle.y) + extents.y};
        return length_squared(offset) <= square(water_.w * 0.5f);
    }
    return point.x - extents.x >= water_.x && point.x + extents.x <= water_.x + water_.w &&
           point.y + extents.y <= floor_at(point.x);
}

Vec Ecosystem::art_point(const Fish& fish, Vec local) const
{
    const float scale = character_cell_.x * fish.body_scale();
    const float x = local.x * scale * fish.turn_width();
    const float y = local.y * scale;
    const float cosine = std::cos(fish.pitch);
    const float sine = std::sin(fish.pitch);
    const float side = fish.facing_right ? 1.0f : -1.0f;
    return fish.position + Vec{side * (x * cosine - y * sine), x * sine + y * cosine};
}

Vec Ecosystem::angler_lure(const Fish& fish) const
{
    const float sway = kAnglerLureSway * std::sin(fish.clock() * kAnglerLureRate);
    return art_point(fish, {kAnglerLureX, kAnglerLureY + kAnglerArtOffsetY + sway});
}

Particle* Ecosystem::food_within(Vec position, float radius, float fullness)
{
    Particle* nearest = nullptr;
    float best = square(radius);
    for (size_t i = 0; i < food_count_; ++i) {
        auto& food = particles_[food_slots_[i]];
        const float distance = length_squared(food.position - position);
        if (food.kind == ParticleKind::Food && food.age < food.life && distance < best &&
            (food.gold || fullness < kFoodNoticeFullness)) {
            nearest = &food;
            best = distance;
        }
    }
    return nearest;
}

bool Ecosystem::tick_turtle(Fish& fish, Vec extents, float dt)
{
    if (night()) {
        if (fish.behavior_ == Fish::Behavior::TurtleRise || fish.behavior_ == Fish::Behavior::TurtleBreathe) {
            finish_behavior(fish);
        }
        return false;
    }
    if (fish.behavior_ == Fish::Behavior::None && fish.state == FishState::Wander && fish.behavior_delay_ <= 0.0f) {
        fish.behavior_ = Fish::Behavior::TurtleRise;
        fish.behavior_delay_ = random(60.0f, 120.0f);
    }
    if (fish.behavior_ != Fish::Behavior::TurtleRise && fish.behavior_ != Fish::Behavior::TurtleBreathe) {
        return false;
    }

    const Vec middle = center(water_);
    const float x = fish.position.x - middle.x;
    const float side = fish.facing_right ? 1.0f : -1.0f;
    const float surface = profile_->hardware.shape == SCREEN_SHAPE_ROUND
                              ? 2.0f * middle.y - floor_at(middle.x + std::abs(x) + extents.x)
                              : water_.y;
    const float top = std::max(surface, clock_boundary(fish.position.x, extents.x));
    const float target_y = top + extents.y + 10.0f;
    const bool rising = fish.behavior_ == Fish::Behavior::TurtleRise;
    if (rising && std::abs(fish.position.y - target_y) < 3.0f) {
        fish.behavior_ = Fish::Behavior::TurtleBreathe;
        fish.behavior_age_ = 0.0f;
        fish.breath_bubbles_ = static_cast<uint8_t>(2 + random_u32() % 2);
    }
    if (fish.behavior_ == Fish::Behavior::TurtleBreathe) {
        const auto bubbles = static_cast<unsigned>(fish.breath_bubbles_);
        const float previous = fish.behavior_age_ - dt;
        for (unsigned i = 0; i < bubbles; ++i) {
            const float at = 0.12f + 0.23f * i;
            if (previous < at && fish.behavior_age_ >= at) {
                const Vec mouth = art_point(fish, {3.12f, -0.72f});
                spawn_particle(ParticleKind::Bubble, mouth, {side * 3.0f, -22.0f}, 4.0f, "°");
            }
        }
        if (fish.behavior_age_ >= 0.8f) {
            finish_behavior(fish);
            return false;
        }
    }
    const float vx = rising ? std::clamp(-x * 0.65f, -26.0f, 26.0f) : side * 5.2f;
    const float vy = std::clamp((target_y - fish.position.y) * 1.2f, -30.0f, 30.0f);
    drive_script(fish, {vx, vy}, dt, rising ? 3.0f : 6.0f);
    return true;
}

bool Ecosystem::tick_territory(size_t index, float base_speed, float dt, bool food_noticed)
{
    auto& fish = fish_[index];
    const auto plants = weeds();
    if (plants.empty()) {
        fish.territory_residents_ = 0;
        if (fish.behavior_ == Fish::Behavior::TerritoryDash) {
            finish_behavior(fish);
        }
        return false;
    }
    const auto tallest = std::max_element(plants.begin(), plants.end(), [](const Seaweed& first, const Seaweed& second) {
        return first.height < second.height;
    });
    const auto depth = TT_SPECIES[SPECIES_ANGELFISH].swim_depth;
    const Vec home{tallest->base.x + 34.0f, water_.y + water_.h * std::lerp(depth.min, depth.max, 0.5f)};
    constexpr float entry_radius = 140.0f;
    constexpr float exit_radius = 160.0f;
    const bool can_patrol = !food_noticed && (fish.state == FishState::Wander || fish.state == FishState::IdleRest);
    const bool can_dash = can_patrol && fish.behavior_ == Fish::Behavior::None && fish.behavior_delay_ <= 0.0f;
    unsigned residents = 0;
    size_t entrant = fish_count_;
    float nearest = square(entry_radius);
    for (size_t i = 0; i < fish_count_; ++i) {
        const auto& intruder = fish_[i];
        if (i == index || crawls(intruder) || intruder.species == SPECIES_GARDEN_EEL ||
            intruder.species == SPECIES_JELLYFISH) {
            continue;
        }
        const unsigned bit = 1u << i;
        const bool was_inside = (fish.territory_residents_ & bit) != 0;
        const float distance = length_squared(intruder.position - home);
        if (distance < square(was_inside ? exit_radius : entry_radius)) {
            residents |= bit;
            if (!was_inside && can_dash && distance < nearest &&
                intruder.state != FishState::Flee && !intruder.scripted_movement()) {
                nearest = distance;
                entrant = i;
            }
        }
    }
    fish.territory_residents_ = static_cast<uint16_t>(residents);
    if (!can_patrol) {
        if (fish.behavior_ == Fish::Behavior::TerritoryDash) {
            finish_behavior(fish);
        }
        return false;
    }
    if (entrant < fish_count_) {
        fish.behavior_ = Fish::Behavior::TerritoryDash;
        fish.behavior_age_ = 0.0f;
        fish.behavior_delay_ = 3.0f;
        fish.behavior_partner_ = static_cast<uint8_t>(entrant);
    }
    if (fish.behavior_ == Fish::Behavior::TerritoryDash) {
        if (fish.behavior_age_ < 0.45f && fish.behavior_partner_ < fish_count_) {
            auto& intruder = fish_[fish.behavior_partner_];
            const Vec toward = intruder.position - fish.position;
            if (length_squared(toward) < square(40.0f) && !intruder.scripted_movement() &&
                !(intruder.species == SPECIES_PUFFER && intruder.state == FishState::Special) &&
                intruder.state != FishState::Flee &&
                intruder.startle_delay < 0.0f) {
                finish_behavior(intruder);
                intruder.flee_origin = fish.position;
                intruder.state = FishState::Flee;
                intruder.state_age = 0.0f;
                intruder.state_limit = intruder.species == SPECIES_JELLYFISH ? 1.0f : 0.9f;
                intruder.food_target_ = 0;
            }
            drive_script(fish, unit(toward) * 120.0f, dt, 8.0f);
            return true;
        }
        finish_behavior(fish);
    }
    const float left = crawl_left(fish_extents_[index]);
    const float right = crawl_right(fish_extents_[index]);
    const float travel = std::min(entry_radius * 0.85f, std::max(0.0f, (right - left) * 0.5f));
    const float first_center = left + travel;
    const float last_center = right - travel;
    const float patrol_center = first_center <= last_center
                                    ? std::clamp(home.x, first_center, last_center)
                                    : (left + right) * 0.5f;
    const Vec patrol{patrol_center + travel * std::sin(fish.clock() * 0.115f),
                     home.y + 14.0f * std::sin(fish.clock() * 0.21f)};
    const float patrol_speed = base_speed * 0.6f;
    fish.position = fish.position + fish.overlap_shift_;
    fish.velocity = limit_speed(fish.velocity, patrol_speed);
    drive_script(fish, limit_speed((patrol - fish.position) * 1.2f + fish.spacing_push_, patrol_speed), dt, 2.0f);
    return true;
}

bool Ecosystem::tick_seahorse(Fish& fish, Vec extents, float dt)
{
    if (fish.state == FishState::Flee) {
        return false;
    }
    const auto plants = weeds();
    if (fish.state != FishState::RestAtWeed) {
        if (fish.weed_rest_cooldown > 0.0f) {
            return false;
        }
        const size_t weed = nearest_weed(fish, std::numeric_limits<float>::infinity());
        if (weed >= plants.size()) {
            fish.weed_rest_cooldown = 0.75f;
            return false;
        }
        fish.rest_weed = weed;
        fish.state = FishState::RestAtWeed;
        fish.state_age = 0.0f;
    }
    if (fish.rest_weed >= plants.size()) {
        fish.state = FishState::Wander;
        fish.state_age = 0.0f;
        finish_behavior(fish);
        return false;
    }
    const Vec anchor = weed_point(plants[fish.rest_weed], 0.45f) + Vec{16.0f, -4.0f};
    if (!fits_water(anchor, extents)) {
        fish.state = FishState::Wander;
        fish.state_age = 0.0f;
        fish.weed_rest_cooldown = 0.75f;
        finish_behavior(fish);
        return false;
    }
    fish.peck_time_ = std::max(0.0f, fish.peck_time_ - dt);
    const Vec toward = anchor - fish.position;
    const float distance = length_squared(toward);
    if (distance > square(6.0f) && fish.anchored_seahorse()) {
        finish_behavior(fish);
    }
    if (fish.behavior_ != Fish::Behavior::SeahorseAnchored &&
        (distance > square(2.0f) || !fish.facing_right || fish.turn_duration > 0.0f)) {
        const float speed = std::min(48.0f, std::sqrt(distance) * 3.5f);
        const bool approach = distance > square(12.0f);
        if (!approach) {
            update_turn(fish, {16.0f, 0.0f}, TT_SPECIES[fish.species].base_speed_px, dt);
        }
        fish.position = fish.position + fish.overlap_shift_;
        drive_script(fish, unit(toward) * speed + fish.spacing_push_, dt, 5.5f, approach);
        return true;
    }

    fish.behavior_ = Fish::Behavior::SeahorseAnchored;
    fish.position = anchor;
    fish.velocity = {};
    fish.pitch = std::lerp(fish.pitch, 0.0f, std::min(1.0f, dt * 10.0f));
    fish.facing_right = true;
    fish.turn_duration = 0.0f;
    fish.tail_time = std::fmod(fish.tail_time + dt, 2.0f);
    confine(fish);
    if (fish.peck_time_ > 0.0f || fish.fullness > 1.55f) {
        return true;
    }
    const Vec local{kSeahorseSnoutX * kSeahorseZoom + kSeahorseArtOffsetX,
                     kSeahorseSnoutY * kSeahorseZoom + kSeahorseArtOffsetY};
    const Vec mouth = art_point(fish, local);
    if (auto* food = food_within(mouth, 22.0f, fish.fullness)) {
        fish.peck_time_ = kSeahorsePeckDuration;
        eat(fish, *food, mouth);
    }
    return true;
}

bool Ecosystem::tick_manta(size_t index, float dt)
{
    auto& fish = fish_[index];
    constexpr float duration = 1.8f;
    constexpr float speed = 40.0f;
    constexpr float radius = speed * duration / (2.0f * kPi);
    const bool due = fish.behavior_ == Fish::Behavior::None && fish.state == FishState::Wander &&
                     fish.behavior_delay_ <= 0.0f;
    const bool preparing = fish.behavior_ == Fish::Behavior::MantaPrepare;
    if (due || preparing) {
        const bool clear = std::none_of(fish_.begin(), fish_.begin() + fish_count_, [&](const Fish& other) {
            return &other != &fish && length_squared(other.position - fish.position) < square(120.0f);
        });
        if (due) {
            fish.behavior_delay_ = random(40.0f, 90.0f);
        }
        if (!clear || (preparing && fish.behavior_age_ >= 6.0f)) {
            finish_behavior(fish);
            return false;
        }
        const auto& art = TT_SPECIES[fish.species];
        const float body_radius = character_cell_.x * fish.body_scale() *
                                  std::sqrt(square(art.art_half_width) + square(art.art_half_height));
        const Vec envelope{body_radius + radius, body_radius + radius};
        const auto fits_flip = [&](Vec position) { return fits_water(position - Vec{0.0f, radius}, envelope); };
        if (fits_flip(fish.position) && fish.turn_duration <= 0.0f) {
            fish.behavior_start_angle_ = fish.pitch;
            fish.behavior_ = Fish::Behavior::MantaFlip;
            fish.behavior_age_ = 0.0f;
            fish.turn_duration = 0.0f;
        } else {
            if (due) {
                float nearest = std::numeric_limits<float>::infinity();
                for (float fraction : {0.5f, 0.16f, 0.84f, 0.12f, 0.88f}) {
                    const Vec spot{water_.x + water_.w * fraction, center(water_).y + radius};
                    const float distance = length_squared(spot - fish.position);
                    if (distance < nearest && fits_flip(spot)) {
                        nearest = distance;
                        fish.maneuver_target_ = spot;
                    }
                }
                if (!std::isfinite(nearest)) {
                    return false;
                }
                fish.behavior_ = Fish::Behavior::MantaPrepare;
                fish.behavior_age_ = 0.0f;
            }
            const Vec toward = fish.maneuver_target_ - fish.position;
            const float speed_to_target = std::min(60.0f, std::sqrt(length_squared(toward)) * 2.6f);
            fish.position = fish.position + fish.overlap_shift_;
            drive_script(fish, unit(toward) * speed_to_target + fish.spacing_push_, dt, 3.0f);
            return true;
        }
    }
    if (fish.behavior_ != Fish::Behavior::MantaFlip) {
        return false;
    }
    const float angle = std::min(fish.behavior_age_, duration) * (2.0f * kPi / duration);
    const float previous = std::max(0.0f, fish.behavior_age_ - dt) * (2.0f * kPi / duration);
    const Vec now = direction(angle);
    const Vec before = direction(previous);
    const float side = fish.facing_right ? 1.0f : -1.0f;
    fish.pitch = fish.behavior_start_angle_ - angle;
    fish.velocity = {side * speed * now.x, -speed * now.y};
    fish.position = fish.position + Vec{side * radius * (now.y - before.y), radius * (now.x - before.x)};
    fish.tail_time = std::fmod(fish.tail_time + dt * 4.0f, 2.0f);
    confine(fish);
    if (fish.behavior_age_ >= duration) {
        finish_behavior(fish);
    }
    return true;
}

bool Ecosystem::tick_angler(size_t index, float dt)
{
    auto& fish = fish_[index];
    if (fish.behavior_ == Fish::Behavior::None && fish.state == FishState::Wander &&
        fish.turn_duration <= 0.0f && fish.behavior_delay_ <= 0.0f) {
        fish.behavior_delay_ = random(20.0f, 40.0f);
        float nearest = square(150.0f);
        const Vec lure = angler_lure(fish);
        for (size_t i = 0; i < fish_count_; ++i) {
            const auto& silver = fish_[i];
            const float distance = length_squared(silver.position - fish.position);
            const Vec envelope = fish_extents_[i] + Vec{28.0f, 28.0f};
            if (silver.species == SPECIES_SILVERFISH &&
                silver.state != FishState::Flee && silver.state != FishState::Orbit && !silver.away_from_school() &&
                distance < nearest && fits_water(lure, envelope)) {
                nearest = distance;
                fish.behavior_partner_ = static_cast<uint8_t>(i);
            }
        }
        if (nearest < square(150.0f)) {
            auto& silver = fish_[fish.behavior_partner_];
            silver.state = FishState::Orbit;
            silver.food_target_ = 0;
            silver.state_age = 0.0f;
            silver.behavior_partner_ = static_cast<uint8_t>(index);
            const Vec start = silver.position - lure;
            silver.behavior_start_angle_ = std::atan2(start.y, start.x);
            silver.orbit_start_radius_ = std::sqrt(length_squared(start));
            fish.turn_duration = 0.0f;
            fish.behavior_ = Fish::Behavior::AnglerLure;
        }
    }
    if (fish.behavior_ != Fish::Behavior::AnglerLure) {
        return false;
    }
    if (fish.behavior_partner_ >= fish_count_ || fish_[fish.behavior_partner_].state != FishState::Orbit) {
        finish_behavior(fish);
        return false;
    }
    const float vx = fish.facing_right ? 16.0f : -16.0f;
    const float vy = std::clamp((water_.y + 0.68f * water_.h - fish.position.y) * 0.4f, -10.0f, 10.0f);
    if (fits_water(angler_lure(fish) + Vec{vx * 0.12f, vy * 0.12f}, fish_extents_[fish.behavior_partner_] + Vec{26.0f, 26.0f})) {
        drive_script(fish, {vx, vy}, dt, 2.0f, false);
    } else {
        drive_script(fish, {}, dt, 8.0f, false);
    }
    return true;
}

bool Ecosystem::tick_orbit(Fish& fish, float dt)
{
    if (fish.behavior_partner_ >= fish_count_ ||
        fish_[fish.behavior_partner_].behavior_ != Fish::Behavior::AnglerLure ||
        fish.state_age >= 3.2f) {
        finish_behavior(fish);
        fish.state = FishState::Wander;
        fish.state_age = 0.0f;
        return false;
    }
    const float approach = std::min(1.0f, fish.state_age / 0.9f);
    const float easing = square(approach) * (3.0f - 2.0f * approach);
    const float ramp = std::min(fish.state_age / 0.35f, 1.0f);
    const float turning_time = fish.state_age - 0.35f * ramp * (1.0f - 0.5f * ramp);
    const float sweep = std::min(turning_time * 4.2f, 4.0f * kPi);
    const float angle = fish.behavior_start_angle_ + sweep;
    const float radius = std::lerp(fish.orbit_start_radius_, 22.0f, easing);
    const Vec target = angler_lure(fish_[fish.behavior_partner_]) + direction(angle) * radius;
    const Vec move = target - fish.position;
    fish.velocity = move * (1.0f / dt);
    fish.position = target;
    update_turn(fish, fish.velocity, TT_SPECIES[fish.species].base_speed_px, dt);
    smooth_pitch(fish, dt);
    fish.tail_time = std::fmod(fish.tail_time + dt * 3.0f, 2.0f);
    confine(fish);
    return true;
}

float Ecosystem::preferred_swim_y(const Fish& fish, Vec extents) const
{
    const bool explores_lower_water = fish.species == SPECIES_NEON_TETRA || fish.species == SPECIES_MANTA_RAY;
    const float depth_drift = fish.species == SPECIES_JELLYFISH
        ? wander_noise(fish.wander_seed ^ 0x5BD1E995u, fish.animation_time * kDepthRoamRate) * kDepthRoamRange
        : std::sin(fish.animation_time * 0.22f + fish.art_seed() * 4.0f) * (explores_lower_water ? 0.24f : kLaneRoamRange)
              + (explores_lower_water ? 0.17f : 0.0f);
    const float depth = std::clamp(swimming_depth(fish) + depth_drift, 0.05f, 0.95f);
    const float bottom = water_.y + water_.h - extents.y;
    const float lane = (depth - 0.05f) / 0.9f;
    if (prism_clock_active()) {
        const float top = prism_clock_flat()
                              ? clock_boundary(fish.position.x, extents.x) + extents.y + kClockClearanceGap
                              : water_.y + character_cell_.y;
        return soft_max(std::lerp(top, bottom, lane), clock_clearance(fish, extents).y, 0.5f * character_cell_.y);
    }
    const float top = clock_boundary(fish.position.x, extents.x) + character_cell_.y;
    return std::lerp(top, bottom, lane);
}

Ecosystem::SwimIntent Ecosystem::wander(size_t index, float base_speed, float dt, float youth)
{
    Fish& fish = fish_[index];
    const auto& definition = TT_SPECIES[fish.species];
    const Vec extents = fish_extents_[index];
    SwimIntent intent;
    Vec& desired = intent.desired;
    const bool prism_clock = prism_clock_active();
    const float lowest_free_y = clock_boundary(fish.position.x, extents.x) + character_cell_.y;
    const ClockClearance clearance = prism_clock ? clock_clearance(fish, extents) : ClockClearance{lowest_free_y, false};
    const float heading_noise = wander_noise(fish.wander_seed, fish.animation_time * 0.64f);
    const float turn_rate = definition.motion == MOTION_GLIDE_WIDE ? 0.6f : 1.0f;
    fish.swim_heading += heading_noise * fish.genes.curiosity * turn_rate * dt;
    fish.swim_heading -= std::sin(2.0f * fish.swim_heading) * kLevelSwimPull * (clearance.active ? 2.0f : 1.0f) * dt;
    float preferred_y = preferred_swim_y(fish, extents);
    Vec cohesion{};
    const School school = definition.schooling ? school_of(index) : School{};
    intent.in_school = school.members > 0;
    if (intent.in_school) {
        const float sociability = temperament(fish).social *
            (0.55f + 1.6f * wander_noise(fish.wander_seed ^ 0x27D4EB2Fu, fish.animation_time * 0.02f));
        const float pull = std::clamp((sociability - 0.2f) / 0.8f, 0.5f, 1.0f);
        if (school.guide != index) {
            intent.school_side = fish_[school.guide].target_facing_right() ? 1.0f : -1.0f;
            const auto velocity = fish_[school.guide].velocity;
            const float advance = intent.school_side * (school.centroid.x - fish.position.x);
            intent.school_speed = std::abs(velocity.x) + std::clamp(advance, -20.0f, base_speed * 0.65f) + 12.0f;
            const float target = std::atan2(velocity.y * 0.6f, intent.school_side * (std::abs(velocity.x) + 18.0f));
            fish.swim_heading += std::remainder(target - fish.swim_heading, 2.0f * kPi) *
                                 kSchoolAlignRate * (clearance.active ? 1.5f : 1.0f) * pull * dt;
        }
        if (fish.state == FishState::Wander && (intent.school_side == 0.0f || intent.school_side == school.wall_side)) {
            intent.school_wall_side = school.wall_side;
        }
        const Vec toward = school.centroid - fish.position;
        const float distance = std::sqrt(length_squared(toward));
        const float spacing = fish_extents_[index].x * 2.0f * (1.0f + 0.2f * overlap_pressure_);
        if (distance > spacing) {
            const float gain = (clearance.active ? 2.8f : 2.0f) * pull;
            const float speed = std::min(base_speed * 1.2f, (distance - spacing) * gain);
            cohesion = toward * (speed / distance);
        }
        const float schooled_y = std::lerp(preferred_y, school.centroid.y, 0.5f * pull);
        preferred_y = prism_clock ? soft_max(schooled_y, std::max(clearance.y, school.clock_clearance),
                                             0.5f * character_cell_.y)
                                  : std::max(schooled_y, lowest_free_y);
    }
    const auto stroke = stroke_profile(definition.motion);
    desired = direction(fish.swim_heading) * (base_speed * std::lerp(stroke.coast, stroke.peak, fish.thrust));
    const bool yielding = clearance.active && preferred_y > fish.position.y &&
                          clearance.y > fish.position.y - character_cell_.y;
    desired.y = desired.y * 0.42f + (preferred_y - fish.position.y) * (yielding ? kClockYieldGain : 0.45f);
    desired = desired + cohesion;
    if (youth > 0.0f) {
        Vec toward{};
        if (intent.in_school) {
            toward = school.centroid - fish.position;
        } else {
            float nearest = std::numeric_limits<float>::max();
            for (const auto& weed : weeds()) {
                const Vec offset = weed.base - Vec{0.0f, weed.height * 0.55f} - fish.position;
                const float distance = length_squared(offset);
                if (distance < nearest) {
                    nearest = distance;
                    toward = offset;
                }
            }
        }
        const float attraction = base_speed * 0.35f * youth;
        desired = desired + Vec{std::clamp(toward.x * 0.65f, -attraction, attraction),
                                std::clamp(toward.y * 0.65f, -attraction, attraction)};
    }
    intent.response = std::lerp(1.6f, 4.5f, fish.thrust);
    return intent;
}

void Ecosystem::move_fish(size_t index, SwimIntent intent, float base_speed, float dt, float swim_dt)
{
    Fish& fish = fish_[index];
    const auto& definition = TT_SPECIES[fish.species];
    const Vec extents = fish_extents_[index];
    auto& desired = intent.desired;
    if (fish.species == SPECIES_TURTLE && night() && fish.state == FishState::Wander) {
        const float side = fish.facing_right ? 1.0f : -1.0f;
        const float bottom = profile_->hardware.shape == SCREEN_SHAPE_ROUND
                                 ? floor_at(fish.position.x + std::copysign(extents.x, fish.position.x - center(water_).x))
                                 : floor_at(fish.position.x);
        desired = {side * 12.0f, std::clamp((bottom - extents.y - 10.0f - fish.position.y) * 1.2f, -20.0f, 20.0f)};
        intent.response = 3.0f;
    }
    if (fish.state != FishState::Flee && length_squared(fish.spacing_push_) > 0.0025f) {
        desired = desired + fish.spacing_push_;
        intent.response = std::max(intent.response, 3.5f);
    }
    const float cruise_floor = base_speed * 0.36f;
    if (fish.state == FishState::Wander && length_squared(desired) < square(cruise_floor)) {
        const float side = std::abs(desired.x) > 2.0f ? desired.x : fish.facing_right ? 1.0f : -1.0f;
        desired.x = std::copysign(std::sqrt(square(cruise_floor) - square(desired.y)), side);
    }
    const bool was_at_wall = fish.wall_contact;
    desired = steer_fish(fish, desired, base_speed, dt);
    if (was_at_wall && !fish.wall_contact) {
        fish.wall_turn_side = random_u32() & 1u ? 1.0f : -1.0f;
    }

    if (fish.species == SPECIES_ANGELFISH && (fish.state == FishState::Wander || fish.state == FishState::IdleRest)) {
        desired = limit_speed(desired, base_speed * 0.6f);
        fish.velocity = limit_speed(fish.velocity, base_speed * 0.6f);
    }
    const bool directional = definition.directional;
    if (directional) {
        const bool following_school = intent.school_side != 0.0f && !fish.wall_contact &&
                                      (fish.state == FishState::Wander || fish.state == FishState::RestAtWeed);
        const bool school_wall = intent.school_wall_side != 0.0f && !fish.wall_contact && fish.turn_duration == 0.0f &&
                                 (intent.school_wall_side > 0.0f) != fish.facing_right;
        const float turn_side = school_wall ? intent.school_wall_side : intent.school_side;
        const Vec facing_intent = following_school || school_wall ? Vec{turn_side * base_speed, desired.y} : desired;
        update_turn(fish, facing_intent, base_speed, dt, following_school, school_wall);
        if (school_wall && fish.turn_duration > 0.0f) {
            if (std::cos(fish.swim_heading) * intent.school_wall_side < 0.0f) {
                fish.swim_heading = std::remainder(kPi - fish.swim_heading, 2.0f * kPi);
            }
            desired.x = std::copysign(desired.x, intent.school_wall_side);
        }
        const bool facing_right = fish.target_facing_right();
        const bool facing_school = facing_right == (intent.school_side > 0.0f);
        if (following_school && facing_school && fish.state == FishState::Wander) {
            const float speed = std::clamp(intent.school_side * desired.x, 0.0f, std::max(0.0f, intent.school_speed));
            desired.x = intent.school_side * speed;
        }
        if (fish.turn_duration > 0.0f) {
            desired = desired * std::lerp(1.0f, 0.6f, std::sin(kPi * fish.turn_age / fish.turn_duration));
        } else if (fish.state == FishState::Wander && definition.motion != MOTION_BOTTOM_CRAWL &&
                   definition.motion != MOTION_CRUISE_LINEAR && !fish.wall_contact &&
                   (!following_school || facing_school) && (desired.x > 0.0f) != fish.facing_right) {
            desired.x = 0.0f;
        }
        if (intent.in_school && fish.state == FishState::Wander && !fish.wall_contact &&
            length_squared(desired) < square(cruise_floor)) {
            const bool moving_right = following_school && !facing_school ? std::cos(fish.swim_heading) > 0.0f : facing_right;
            const float horizontal = std::sqrt(square(cruise_floor) - square(desired.y));
            desired.x = moving_right ? horizontal : -horizontal;
        }
    }
    fish.velocity = fish.velocity + (desired - fish.velocity) * std::min(1.0f, dt * intent.response);
    constrain_horizontal_velocity(fish);
    if (!directional && std::abs(fish.velocity.x) > 2.0f) {
        fish.facing_right = fish.velocity.x > 0.0f;
    }
    if (definition.motion != MOTION_BOTTOM_CRAWL) {
        smooth_pitch(fish, dt);
    }
    fish.position = fish.position + fish.velocity * swim_dt;
    if (fish.state != FishState::Flee) {
        fish.position = fish.position + fish.overlap_shift_;
    }
    confine(fish);
}

void Ecosystem::tick_fish(size_t index, float dt, float swim_dt)
{
    Fish& fish = fish_[index];
    const auto& definition = TT_SPECIES[fish.species];
    const auto& mood = temperament(fish);
    const Vec extents = fish_extents_[index];
    const float youth = 0.5f * (kAdultBodyStage - fish.body_stage());
    const float escape_scale = 1.0f + 0.2f * youth;
    auto transition = [&](FishState state, float duration = 0.0f) {
        if (fish.state == FishState::RestAtWeed) {
            fish.weed_rest_cooldown = random(5.0f, 12.0f);
        }
        fish.state = state;
        if (state != FishState::SeekFood) {
            fish.food_target_ = 0;
        }
        fish.state_age = 0.0f;
        fish.state_limit = duration;
    };
    const auto start_weed_rest = [&](bool hiding) {
        const float radius = hiding ? 320.0f : profile_->scene.has_wide_aquascape ? 300.0f : 220.0f;
        const size_t nearest = nearest_weed(fish, radius);
        if (nearest == kMaxWeeds) {
            return false;
        }
        fish.rest_weed = nearest;
        fish.rest_fraction = hiding ? random(0.30f, 0.60f) : random(0.35f, 0.85f);
        fish.rest_side = random_u32() & 1u ? 1.0f : -1.0f;
        fish.hiding_at_weed = hiding;
        const float duration = hiding ? random(3.5f, 6.0f) : random(3.0f, 7.0f);
        transition(FishState::RestAtWeed, duration * (night() ? 1.5f : 1.0f));
        return true;
    };
    const auto away_from_threat = [&] {
        const Vec offset = fish.position - fish.flee_origin;
        const Vec away = length_squared(offset) > 0.01f ? unit(offset) : direction(fish.swim_heading);
        return definition.motion == MOTION_BOTTOM_CRAWL ? Vec{away.x < 0.0f ? -1.0f : 1.0f, 0.0f} : away;
    };
    fish.state_age += dt;
    fish.knock_flash_time_ = std::max(0.0f, fish.knock_flash_time_ - dt);
    fish.weed_rest_cooldown = std::max(0.0f, fish.weed_rest_cooldown - dt);
    fish.animation_time += dt;
    if (fish.animation_time >= 2000.0f) {
        fish.animation_time -= 2000.0f;
    }
    fish.fullness = std::max(0.0f, fish.fullness - dt * 0.0625f);
    const float hunger_factor = seconds_since_feed_ >= 86400 ? 0.7f : 1.0f;
    const float base_speed = definition.base_speed_px * mood.vigor * hunger_factor * (night() ? 0.7f : 1.0f);
    advance_stroke(fish, dt);
    if (fish.arriving_) {
        finish_behavior(fish);
        if (tick_transit(fish, dt)) {
            return;
        }
        fish.arriving_ = false;
        confine(fish);
    }
    if (fish.behavior_ != Fish::Behavior::None) {
        fish.behavior_age_ += dt;
    }
    if (fish.behavior_delay_ > 0.0f) {
        fish.behavior_delay_ = std::max(0.0f, fish.behavior_delay_ - dt);
    }

    if (fish.startle_delay >= 0.0f) {
        fish.startle_delay -= dt;
        if (fish.startle_delay < 0.0f) {
            fish.startle_delay = -1.0f;
            finish_behavior(fish);
            transition(FishState::Flee, 0.8f + 0.9f * fish.genes.timidity);
            fish.velocity = away_from_threat() * (base_speed * 2.6f * std::sqrt(fish.genes.timidity) * escape_scale);
        }
    }

    if (fish.away_from_school() && tick_school_break(fish, base_speed, dt)) {
        return;
    }

    if (fish.state == FishState::Orbit && tick_orbit(fish, dt)) {
        return;
    }
    if (fish.behavior_ == Fish::Behavior::ClockCrossing && tick_clock_crossing(fish, base_speed, dt)) {
        return;
    }
    const Particle* territory_food = nullptr;
    switch (fish.species) {
    case SPECIES_TURTLE:
        if (tick_turtle(fish, extents, dt)) return;
        break;
    case SPECIES_ANGELFISH:
        if (fish.state == FishState::Wander || fish.state == FishState::IdleRest) {
            territory_food = nearest_food(fish);
        }
        if (tick_territory(index, base_speed, dt, territory_food != nullptr)) return;
        break;
    case SPECIES_SEAHORSE:
        if (tick_seahorse(fish, extents, dt)) return;
        break;
    case SPECIES_MANTA_RAY:
        if (tick_manta(index, dt)) return;
        break;
    case SPECIES_ANGLER:
        if (tick_angler(index, dt)) return;
        break;
    default:
        break;
    }

    SwimIntent intent;
    Vec& desired = intent.desired;
    switch (fish.state) {
    case FishState::Orbit:
        break;
    case FishState::Wander: {
        if (const Particle* noticed = fish.species == SPECIES_ANGELFISH ? territory_food : nearest_food(fish)) {
            transition(FishState::Hesitate, food_reaction_delay(fish, *noticed) * random(0.8f, 1.25f));
        } else if (rests_at_weed(fish) && fish.state_age > 5.0f && fish.weed_rest_cooldown == 0.0f &&
                   random(0.0f, 1.0f) < dt * 0.10f * mood.rest * (night() ? 2.0f : 1.0f) &&
                   start_weed_rest(false)) {
            break;
        } else if (fish.state_age > 6.0f && random(0.0f, 1.0f) < dt * 0.02f * mood.rest) {
            transition(FishState::IdleRest, random(1.5f, 4.0f) * std::sqrt(mood.rest));
        }
        intent = wander(index, base_speed, dt, youth);
        if ((definition.motion == MOTION_JELLY_PULSE || definition.motion == MOTION_BOTTOM_CRAWL ||
             definition.motion == MOTION_CRUISE_LINEAR) && fish.state == FishState::Wander) {
            transition(FishState::Special, random(2.6f, 4.4f));
        }
        break;
    }
    case FishState::Hesitate: {
        const Particle* noticed = nearest_food(fish);
        desired = fish.velocity * 0.8f;
        if (noticed) {
            desired = desired + unit(noticed->position - fish.position) * (base_speed * 0.3f);
        }
        if (fish.state_age >= fish.state_limit) {
            transition(noticed ? FishState::SeekFood : FishState::Wander);
            if (noticed) {
                fish.food_target_ = noticed->food_ticket_;
            }
        }
        break;
    }
    case FishState::SeekFood:
        if (Particle* food = nearest_food(fish)) {
            fish.food_target_ = food->food_ticket_;
            const Vec offset = food->position - fish.position;
            const Vec reach = fish_half_extent(fish);
            const float gap = std::max(0.0f, std::sqrt(length_squared(offset)) - reach.x);
            const float dash = base_speed * 1.95f + 16.0f;
            float speed = dash;
            if (gap < kFoodSnapRadius) {
                speed = dash * 1.15f;
                intent.response = 7.0f;
            } else if (gap < kFoodSlowRadius) {
                speed = std::lerp(base_speed * 0.7f, dash,
                                  (gap - kFoodSnapRadius) / (kFoodSlowRadius - kFoodSnapRadius));
            }
            desired = unit(offset) * speed;
            if (std::abs(offset.x) <= reach.x + 5.0f && std::abs(offset.y) <= reach.y + 5.0f) {
                const Vec mouth = art_point(fish, {definition.art_half_width * 0.8f, 0.0f});
                eat(fish, *food, mouth);
                if (fish.fullness > 1.55f) {
                    transition(FishState::IdleRest, random(1.1f, 2.2f));
                } else {
                    transition(FishState::Hesitate, random(0.25f, 0.55f));
                }
            }
        } else {
            transition(FishState::Wander);
        }
        break;
    case FishState::IdleRest: {
        desired.y += std::sin(fish.animation_time * 1.3f + static_cast<float>(fish.wander_seed % 7u)) * 3.0f;
        intent.response = 2.0f;
        const Particle* noticed = fish.fullness < kFoodNoticeFullness
            ? (fish.species == SPECIES_ANGELFISH ? territory_food : nearest_food(fish))
            : nullptr;
        if (noticed) {
            transition(FishState::Hesitate, food_reaction_delay(fish, *noticed) * random(1.1f, 1.6f));
        } else if (fish.state_age >= fish.state_limit) {
            transition(FishState::Wander);
        }
        break;
    }
    case FishState::RestAtWeed: {
        const Particle* noticed = nearest_food(fish);
        const auto plants = weeds();
        if (noticed) {
            transition(FishState::Hesitate, food_reaction_delay(fish, *noticed) * random(1.1f, 1.6f));
            break;
        }
        if (fish.rest_weed >= plants.size() || fish.state_age >= fish.state_limit) {
            transition(FishState::Wander);
            break;
        }
        Vec anchor = weed_point(plants[fish.rest_weed], fish.rest_fraction);
        anchor.x += fish.rest_side * extents.x * 0.35f;
        const Vec toward = anchor - fish.position;
        desired = {std::clamp(toward.x * 1.4f, -base_speed * 1.6f, base_speed * 1.6f),
                   std::clamp(toward.y * 1.4f, -base_speed, base_speed)};
        if (length_squared(toward) < square(14.0f)) {
            const float drift = std::sin(fish.animation_time * 0.8f + fish.art_seed()) * 6.0f;
            desired = {std::clamp(desired.x * 0.5f + drift, -6.0f, 6.0f),
                       std::clamp(desired.y * 0.5f, -6.0f, 6.0f)};
            const School school = definition.schooling ? school_of(index) : School{};
            if (school.members != 0 && school.guide != index) {
                intent.school_side = fish_[school.guide].target_facing_right() ? 1.0f : -1.0f;
            }
        }
        intent.response = fish.hiding_at_weed ? 3.5f : 1.8f;
        if (random(0.0f, 1.0f) < dt * 0.22f) {
            const float mouth_x = fish.position.x + (fish.facing_right ? 0.9f : -0.9f) * extents.x;
            spawn_particle(ParticleKind::Bubble, {mouth_x, fish.position.y - 3.0f},
                           {0.0f, -20.0f}, kBubbleLifeLimit, "°");
        }
        break;
    }
    case FishState::Flee: {
        const float alert = std::max(0.0f, 1.0f - fish.state_age / fish.state_limit);
        const Vec away = away_from_threat();
        desired = away * (base_speed * escape_scale * std::lerp(1.0f, 2.4f, alert));
        intent.response = 9.0f * fish.genes.timidity;
        if (fish.state_age >= fish.state_limit) {
            fish.swim_heading = std::atan2(away.y, away.x);
            if (fish.genes.timidity > 1.0f && rests_at_weed(fish) && start_weed_rest(true)) {
                break;
            }
            if (fish.genes.timidity > 1.15f && definition.motion == MOTION_SWIM_STANDARD && !weeds().empty()) {
                transition(FishState::IdleRest, random(1.5f, 3.0f) * fish.genes.timidity);
            } else {
                transition(FishState::Wander);
            }
        }
        break;
    }
    case FishState::Special:
        if (definition.motion == MOTION_JELLY_PULSE) {
            const float pulse = std::sin(fish.state_age * kJellyPulseRate);
            float rise = 1.0f;
            const bool jelly = fish.species == SPECIES_JELLYFISH;
            if (clock_visible_ && jelly) {
                const float headroom = fish.position.y - extents.y - clock_boundary(fish.position.x, extents.x);
                rise = std::clamp(headroom / (2.0f * character_cell_.y), 0.0f, 1.0f);
            }
            const float up = jelly ? 1.0f : 1.4f;
            const float down = jelly ? 0.7f : 0.44f;
            desired = {base_speed * (fish.facing_right ? 0.45f : -0.45f),
                       -base_speed * pulse * (pulse > 0.0f ? up * rise : down)};
            if (jelly || fish.species == SPECIES_SEAHORSE) {
                desired.y += (preferred_swim_y(fish, extents) - fish.position.y) * 0.45f;
            }
        } else if (definition.motion == MOTION_BOTTOM_CRAWL) {
            const auto stroke = stroke_profile(definition.motion);
            desired.x = base_speed * std::cos(fish.swim_heading) * std::lerp(stroke.coast, stroke.peak, fish.thrust);
        } else {
            desired.x = base_speed * std::cos(fish.swim_heading);
        }
        if (fish.state_age >= fish.state_limit) {
            transition(FishState::Wander);
        }
        break;
    }

    move_fish(index, intent, base_speed, dt, swim_dt);
    const float speed = std::sqrt(length_squared(fish.velocity));
    const float speed_drive = std::clamp(speed / (base_speed * 2.0f), 0.0f, 1.0f);
    float tail_drive = fish.state == FishState::Wander ? std::max(fish.thrust, speed_drive * 0.5f) : speed_drive;
    if (fish.turn_duration > 0.0f) {
        tail_drive = std::max(tail_drive, 0.7f);
    }
    const float tail_rate = 1.0f + 0.3f * youth;
    const float cadence = crawls(fish) ? std::lerp(0.85f, 1.15f, (fish.wander_seed & 0xffu) / 255.0f) : 1.0f;
    fish.tail_time = std::fmod(fish.tail_time + swim_dt * cadence * tail_rate / std::lerp(0.9f, 0.14f, tail_drive), 2.0f);

    if (seconds_since_feed_ >= 86400 && random(0.0f, 1.0f) < dt * 0.008f) {
        spawn_particle(ParticleKind::Monologue, fish.position + Vec{0.0f, -16.0f},
                       {0.0f, -11.0f}, 1.6f, "?");
    } else if (fish.state == FishState::IdleRest && random(0.0f, 1.0f) < dt * 0.012f) {
        spawn_particle(ParticleKind::Monologue, fish.position + Vec{0.0f, -16.0f},
                       {0.0f, -11.0f}, 1.8f, next_monologue());
    }
}

void Ecosystem::update_trail(Fish& fish, float start_x, bool was_turning)
{
    if (!fish.neon_evo_ || was_turning || fish.turn_duration > 0.0f) {
        fish.trail_distance_ = 0.0f;
        return;
    }
    const float behind = fish.facing_right ? -1.0f : 1.0f;
    const float forward = (start_x - fish.position.x) * behind;
    if (forward <= 0.0f) {
        return;
    }
    fish.trail_distance_ += forward;
    const float interval = 0.85f * character_cell_.x;
    while (fish.trail_distance_ >= interval) {
        fish.trail_distance_ -= interval;
        constexpr const char* glyphs[]{"·", "+", "*"};
        const float gap = fish_half_extent(fish).x + 0.6f * character_cell_.x;
        if (auto* particle = spawn_particle(ParticleKind::Trail, fish.position + Vec{behind * gap, 0.0f},
                                            {behind * 10.0f, -4.0f}, 0.9f, glyphs[fish.trail_count_ % 3])) {
            particle->variant = fish.trail_count_ % 2;
            fish.trail_count_ = (fish.trail_count_ + 1) % 6;
        }
    }
}

void Ecosystem::tick_particles(float dt)
{
    for (size_t i = 0; i < particle_count_;) {
        auto& particle = particles_[i];
        particle.age += dt;
        if (particle.age >= particle.life || particle.position.y < viewport_.y - 12.0f) {
            particle = particles_[--particle_count_];
            continue;
        }
        const float sway_strength = particle.kind == ParticleKind::Bubble ? 8.0f :
                                     particle.kind == ParticleKind::Food && particle.velocity.y != 0.0f ? 2.0f : 0.0f;
        const float sway = sway_strength != 0.0f ? std::sin(particle.phase + particle.age * 3.6f) * sway_strength : 0.0f;
        particle.position = particle.position + (particle.velocity + Vec{sway, 0.0f}) * dt;
        if (particle.kind == ParticleKind::Splash) {
            particle.velocity.y += 240.0f * dt;
        } else if (particle.kind == ParticleKind::Food) {
            particle.velocity.y = std::min(particle.drift_speed, particle.velocity.y + 115.0f * dt);
            const float inset = profile_->hardware.shape == SCREEN_SHAPE_ROUND ? character_cell_.x : 0.0f;
            particle.position.x = std::clamp(particle.position.x, water_.x + inset, water_.x + water_.w - inset);
            const float floor = floor_at(particle.position.x);
            particle.position.y = std::clamp(particle.position.y, food_ceiling_at(particle.position.x), floor);
            if (particle.position.y >= floor && particle.velocity.y >= 0.0f) {
                particle.velocity.y = 0.0f;
                if (particle.floor_life > 0.0f) {
                    particle.life = particle.age + particle.floor_life;
                    particle.floor_life = 0.0f;
                }
            }
        } else if (particle.kind == ParticleKind::Bubble) {
            if (profile_->hardware.shape == SCREEN_SHAPE_ROUND) {
                const Vec origin = center(water_);
                const Vec offset = particle.position - origin;
                const float radius = std::min(viewport_.w, viewport_.h) * 0.5f - 14.0f;
                const float distance_sq = length_squared(offset);
                if (distance_sq > square(radius)) {
                    particle.position = origin + offset * (radius / std::sqrt(distance_sq));
                }
            }
            const float surface = water_.y + (profile_->hardware.shape == SCREEN_SHAPE_ROUND ? 7.0f : 0.0f);
            if (particle.position.y <= surface) {
                particle = particles_[--particle_count_];
                continue;
            }
        }
        ++i;
    }

    for (size_t i = 0; i < ripple_count_;) {
        auto& ripple = ripples_[i];
        ripple.age += dt;
        if (ripple.age >= kRippleDuration) {
            ripple = ripples_[--ripple_count_];
        } else {
            ++i;
        }
    }
}

void Ecosystem::start_cameo(SpeciesId species, Vec position)
{
    cameo_ = {};
    cameo_.species = species;
    cameo_.state = FishState::Special;
    cameo_.feed_count = kAdultFeedCount;
    cameo_.position = position;
    cameo_.facing_right = position.x < center(water_).x;
    cameo_active_ = true;
    cameo_opacity_ = species == SPECIES_SEAHORSE ? 0.0f : 1.0f;
    cameo_bubble_timer_ = 0.0f;

    if (!unlocked(species)) {
        unlocked_mask_ |= 1u << species;
        ++urgent_revision_;
    }
    if (species == SPECIES_SUBMARINE) {
        const auto extent = fish_half_extent(cameo_);
        cameo_.position.x = water_.x - extent.x;
        cameo_.facing_right = true;
        cameo_.velocity.x = TT_SPECIES[species].base_speed_px;
    } else if (species == SPECIES_PUFFER) {
        puffer_cameo_phase_ = PufferCameoPhase::Arriving;
        cameo_.state = FishState::Wander;
        const auto extent = fish_half_extent(cameo_);
        cameo_.position.x = cameo_.facing_right ? viewport_.x - extent.x : viewport_.x + viewport_.w + extent.x;
        cameo_.position.y = std::clamp(position.y, water_.y + extent.y, water_.y + water_.h - extent.y);
        const float speed = TT_SPECIES[species].base_speed_px;
        cameo_.velocity.x = cameo_.facing_right ? speed : -speed;
    } else {
        confine(cameo_);
    }
}

void Ecosystem::check_eggs(float dt)
{
    const float threshold = profile_->scene.seahorse_weed_ratio;
    for (auto& weed : active_weeds()) {
        if (weed.max_ratio > threshold && weed.height > water_.h * threshold) {
            weed.overgrown_seconds += dt;
        }
    }
    if (cameo_active_) {
        return;
    }
    if (puffer_pending_) {
        puffer_pending_ = false;
        start_cameo(SPECIES_PUFFER, puffer_origin_);
        return;
    }
    if (submarine_pending_) {
        submarine_pending_ = false;
        start_cameo(SPECIES_SUBMARINE, {water_.x, water_.y + water_.h * 0.34f});
        return;
    }
    if (unlocked(SPECIES_SEAHORSE)) {
        return;
    }
    for (const auto& weed : weeds()) {
        if (weed.overgrown_seconds >= kSeahorseRequiredTime && random(0.0f, 1.0f) < dt * 0.035f) {
            start_cameo(SPECIES_SEAHORSE, weed_point(weed, 0.82f));
            return;
        }
    }
}

void Ecosystem::tick_puffer_cameo(float dt)
{
    const float time = cameo_.animation_time;
    if (time >= kPufferCameoTimeout) {
        cameo_opacity_ = std::max(0.0f, 1.0f - (time - kPufferCameoTimeout) / kCameoFadeOut);
        cameo_active_ = cameo_opacity_ > 0.0f;
        return;
    }

    switch (puffer_cameo_phase_) {
    case PufferCameoPhase::Arriving:
        if (time >= kPufferArrivalTimeout ||
            length_squared(cameo_.position - puffer_origin_) <= square(kPufferArrivalDistance)) {
            puffer_cameo_phase_ = PufferCameoPhase::Puffed;
            cameo_.state = FishState::Special;
            cameo_.state_age = 0.0f;
            cameo_.velocity = {};
        }
        break;
    case PufferCameoPhase::Puffed:
        if (cameo_.state_age >= kPufferDuration) {
            puffer_cameo_phase_ = PufferCameoPhase::Leaving;
            cameo_.state = FishState::Wander;
            cameo_.facing_right = cameo_.position.x >= center(water_).x;
            const float speed = TT_SPECIES[SPECIES_PUFFER].base_speed_px;
            cameo_.velocity.x = cameo_.facing_right ? speed : -speed;
        }
        break;
    case PufferCameoPhase::Leaving:
        break;
    }

    cameo_.position = cameo_.position + cameo_.velocity * dt;
    if (puffer_cameo_phase_ == PufferCameoPhase::Leaving) {
        const float extent = fish_half_extent(cameo_).x;
        cameo_active_ = cameo_.facing_right ? cameo_.position.x - extent <= viewport_.x + viewport_.w
                                          : cameo_.position.x + extent >= viewport_.x;
    }
}

void Ecosystem::tick_cameo(float dt, float swim_dt)
{
    cameo_.state_age += dt;
    cameo_.animation_time += dt;
    const float move_dt = cameo_.species == SPECIES_SEAHORSE ? swim_dt : dt;
    cameo_.tail_time += move_dt / 0.42f;
    const float time = cameo_.state_age;
    switch (cameo_.species) {
    case SPECIES_PUFFER:
        tick_puffer_cameo(dt);
        if (!cameo_active_) {
            puffer_ready_at_ = elapsed_ + kPufferCooldown;
        }
        return;
    case SPECIES_SEAHORSE:
        cameo_.velocity = {cameo_.facing_right ? 13.0f : -13.0f, -9.0f + std::sin(time * 3.7f) * 8.0f};
        cameo_opacity_ = std::clamp(std::min(time / kSeahorseCameoFadeIn,
                                            (kSeahorseCameoDuration - time) / kCameoFadeOut), 0.0f, 1.0f);
        cameo_active_ = time < kSeahorseCameoDuration;
        break;
    case SPECIES_SUBMARINE:
        if (clock_visible_) {
            const float mid_x = center(water_).x;
            const float extent_y = fish_half_extent(cameo_).y;
            cameo_.position.y = std::clamp(cameo_.position.y, clock_boundary(mid_x) + extent_y,
                                          floor_at(mid_x) - extent_y);
        }
        cameo_bubble_timer_ -= dt;
        if (cameo_bubble_timer_ <= 0.0f && cameo_.position.x >= water_.x &&
            cameo_.position.x <= water_.x + water_.w) {
            for (int i = -1; i <= 1; ++i) {
                constexpr const char* glyphs[]{"o", "°", "·"};
                spawn_particle(ParticleKind::Bubble, cameo_.position + Vec{8.0f * i, -10.0f},
                               {i * 4.0f, -24.0f}, kBubbleLifeLimit, glyphs[i + 1]);
            }
            cameo_bubble_timer_ = 0.46f;
        }
        cameo_active_ = cameo_.position.x <= water_.x + water_.w + fish_half_extent(cameo_).x;
        break;
    default:
        cameo_active_ = false;
        break;
    }
    smooth_pitch(cameo_, dt);
    cameo_.position = cameo_.position + cameo_.velocity * move_dt;
    if (cameo_.species != SPECIES_SUBMARINE) {
        confine(cameo_);
    }
}

void Ecosystem::tick_weeds(float dt)
{
    for (auto& weed : active_weeds()) {
        const float ratio = weed.height / water_.h;
        if (ratio < weed.max_ratio) {
            const float pace = night() ? kNightWeedGrowth : 1.0f;
            const float growth = pace * (weed.rate_per_hour / 3600.0f) * std::max(ratio, kWeedGrowthFloor) *
                                 (1.0f - ratio / weed.max_ratio);
            weed.height = std::min(weed.height + dt * water_.h * growth, weed.max_ratio * water_.h);
        }

        float target = 0.0f;
        for (size_t i = 0; i < fish_count_; ++i) {
            const auto& fish = fish_[i];
            if (fish.species == SPECIES_GARDEN_EEL || crawls(fish) ||
                !within(fish.position.y, weed.base.y - weed.height - 10.0f, weed.base.y)) {
                continue;
            }
            const float dx = weed.base.x - fish.position.x;
            const float reach = fish_extents_[i].x + 14.0f;
            if (std::abs(dx) < reach) {
                const float bend = std::copysign(9.0f * (1.0f - std::abs(dx) / reach), dx);
                if (std::abs(bend) > std::abs(target)) {
                    target = bend;
                    weed.bend_y = fish.position.y;
                }
            }
        }
        weed.bend = std::lerp(weed.bend, target, std::min(1.0f, dt * (target != 0.0f ? 6.0f : 2.5f)));
        if (target == 0.0f && std::abs(weed.bend) < 0.02f) {
            weed.bend = 0.0f;
        }
    }
}

void Ecosystem::update_neon_evolution()
{
    std::array<Fish*, SPECIES_COUNT> strongest{};
    std::array<Fish*, SPECIES_COUNT> evolved{};
    size_t evolved_count = 0;
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.feed_count < kNeonEvoFeedCount || fish.species == SPECIES_GARDEN_EEL ||
            fish.species == SPECIES_ANGLER) {
            fish.neon_evo_ = false;
            continue;
        }
        auto& best = strongest[fish.species];
        if (!best || fish.feed_count > best->feed_count) {
            best = &fish;
        }
        if (fish.neon_evo_) {
            evolved[fish.species] = &fish;
            ++evolved_count;
        }
    }

    const auto can_replace = [](const Fish& candidate, const Fish& current) {
        return candidate.feed_count > current.feed_count &&
               candidate.feed_count - current.feed_count >= kNeonEvoSwapMargin;
    };
    Fish* weakest = nullptr;
    for (size_t species = 0; species < evolved.size(); ++species) {
        auto*& current = evolved[species];
        if (!current) {
            continue;
        }
        auto* best = strongest[species];
        if (can_replace(*best, *current)) {
            current->neon_evo_ = false;
            best->neon_evo_ = true;
            current = best;
        }
        if (!weakest || current->feed_count < weakest->feed_count) {
            weakest = current;
        }
    }

    while (true) {
        Fish* candidate = nullptr;
        for (size_t species = 0; species < strongest.size(); ++species) {
            auto* best = strongest[species];
            if (!evolved[species] && best && (!candidate || best->feed_count > candidate->feed_count)) {
                candidate = best;
            }
        }
        if (!candidate) {
            break;
        }
        if (evolved_count == kNeonEvoTankLimit) {
            if (can_replace(*candidate, *weakest)) {
                weakest->neon_evo_ = false;
                candidate->neon_evo_ = true;
            }
            break;
        }
        candidate->neon_evo_ = true;
        evolved[candidate->species] = candidate;
        if (!weakest || candidate->feed_count < weakest->feed_count) {
            weakest = candidate;
        }
        ++evolved_count;
    }
}

void Ecosystem::step(float dt)
{
    if (!(dt > 0.0f) || !std::isfinite(dt)) {
        return;
    }
    elapsed_ += dt;
    weed_sway_phase_ = std::fmod(weed_sway_phase_ + dt * 1.65f, 2.0f * kPi);
    second_accumulator_ += dt;
    if (second_accumulator_ >= 1.0f) {
        const auto seconds = static_cast<uint32_t>(second_accumulator_);
        second_accumulator_ -= seconds;
        const auto previous_minutes = running_seconds_ / 60;
        running_seconds_ = saturating_add(running_seconds_, seconds);
        seconds_since_feed_ = saturating_add(seconds_since_feed_, seconds);
        if (running_seconds_ / 3600 > previous_minutes / 60) {
            announce_hour();
        }
        if (fish_count_ > 0) {
            add_points(running_seconds_ / 60 - previous_minutes);
        }
        for (size_t i = 0; i < fish_count_; ++i) {
            fish_[i].age_seconds = saturating_add(fish_[i].age_seconds, seconds);
        }
    }

    bubble_timer_ -= dt;
    if (bubble_timer_ <= 0.0f) {
        const auto variant = random_u32() % 3;
        constexpr float rise_speeds[]{23.0f, 27.0f, 32.0f};
        constexpr const char* glyphs[]{"o", "°", "·"};
        const float x = water_.x + water_.w * random(0.10f, 0.90f);
        const float speed = rise_speeds[variant];
        const float y = floor_at(x) - 5.0f;
        spawn_particle(ParticleKind::Bubble, {x, y}, {0.0f, -speed}, kBubbleLifeLimit, glyphs[variant]);
        bubble_timer_ += random(kBubbleIntervalMin, kBubbleIntervalMax);
    }

    float swim_dt = dt;
    if (companion_busy_) {
        swim_dt *= 1.0f + 0.6f * *companion_busy_;
        companion_bubble_timer_ -= dt;
        if (companion_bubble_timer_ <= 0.0f) {
            constexpr float rise_speeds[]{34.0f, 42.0f, 52.0f};
            constexpr const char* glyphs[]{"o", "°", "·"};
            const auto variant = random_u32() % 3;
            const float x = water_.x + water_.w * random(0.05f, 0.95f);
            spawn_particle(ParticleKind::Bubble, {x, floor_at(x) - 5.0f}, {0.0f, -rise_speeds[variant]},
                           6.0f, glyphs[variant]);
            companion_bubble_timer_ += 1.0f / (10.0f + 10.0f * *companion_busy_);
        }
    } else {
        companion_bubble_timer_ = 0.0f;
    }

    tick_particles(dt);
    index_food();
    update_neon_evolution();
    bool has_eels = false;
    for (size_t i = 0; i < fish_count_; ++i) {
        auto& fish = fish_[i];
        if (fish.species == SPECIES_GARDEN_EEL) {
            has_eels = true;
        } else {
            const float target = fish.target_body_scale();
            if (fish.shown_scale_ == 0.0f) {
                fish.shown_scale_ = target;
            } else {
                fish.shown_scale_ += (target - fish.shown_scale_) * std::min(1.0f, dt * kGrowthRate);
            }
        }
        fish_extents_[i] = fish_half_extent(fish);
    }
    tick_weeds(dt);
    if (has_eels) {
        for (size_t i = 0; i < fish_count_; ++i) {
            if (fish_[i].species == SPECIES_GARDEN_EEL) {
                tick_garden_eel(fish_[i], dt);
                feed_garden_eel(fish_[i], dt);
            }
        }
    }
    schedule_clock_crossing(dt);
    schedule_school_break(dt);
    std::array<float, kMaxFish> trail_start_x;
    std::array<bool, kMaxFish> was_turning;
    for (size_t i = 0; i < fish_count_; ++i) {
        trail_start_x[i] = fish_[i].position.x;
        was_turning[i] = fish_[i].turn_duration > 0.0f;
        if (fish_[i].species != SPECIES_GARDEN_EEL) {
            tick_fish(i, dt, swim_dt);
        }
    }
    if (cameo_active_) {
        tick_cameo(dt, swim_dt);
    }
    tick_departing(dt);
    check_eggs(dt);
    resolve_overlaps(dt);
    for (size_t i = 0; i < fish_count_; ++i) {
        update_trail(fish_[i], trail_start_x[i], was_turning[i]);
    }
}

}
