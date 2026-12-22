#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "board_description.h"
#include "species.h"
#include "language.h"

namespace tt {

constexpr bool valid_wall_clock(uint64_t unix_seconds)
{
    return unix_seconds >= 946684800 && unix_seconds <= 253402300799;
}

struct Vec {
    float x{};
    float y{};
};

struct Rect {
    float x{};
    float y{};
    float w{};
    float h{};
};

enum class EdgeSide { Left, Right, Top, Bottom };
enum class FishState { Wander, Hesitate, SeekFood, IdleRest, RestAtWeed, Flee, Special, Orbit };
enum class ParticleKind { Food, Bubble, Debris, Feedback, Trail, Monologue, Splash, MealBubble };
enum class FishCapacity { Available, VolumeLimit, CountLimit };
enum class FishStock { Available, Locked, VolumeLimit, CountLimit, InsufficientPoints };

struct Genes {
    float appetite = 1.0f;
    float timidity = 1.0f;
    float curiosity = 1.0f;
    float preferred_depth = 0.5f;
};

struct Fish {
    Vec position{};
    Vec velocity{};
    SpeciesId species = SPECIES_SILVERFISH;
    FishState state = FishState::Wander;
    Genes genes{};
    uint32_t feed_count{};
    uint32_t age_seconds{};
    uint64_t birth_unix_seconds{};
    uint8_t personality{};

    GrowthStage stage() const;
    float glow(bool night = false) const;
    float art_seed() const { return static_cast<float>(wander_seed & 0xFFu) / 160.0f; }
    bool faces_right() const { return facing_right; }
    float turn_width() const;
    unsigned body_stage() const;
    float target_body_scale() const;
    float body_scale() const;
    float eel_extension() const { return eel_extension_; }
    bool special_pose() const;
    bool arriving() const { return arriving_; }
    float seahorse_peck_offset() const;
    const std::array<float, 3>& eel_lean() const { return eel_lean_; }
    bool scripted_movement() const;
    bool anchored_seahorse() const;
    float pulse() const;
    float swim_phase() const { return tail_time * 0.5f; }
    float clock() const { return animation_time; }
    float pitch{};
    float knock_flash() const { return knock_flash_time_ / kKnockFlashSeconds; }

private:
    friend class Ecosystem;
    friend struct SchoolEdgeTest;
    friend struct CrowdMotionTest;
    enum class Behavior : uint8_t {
        None, TurtleRise, TurtleBreathe, TerritoryDash, SeahorseAnchored, MantaPrepare, MantaFlip, AnglerLure,
        ClockCrossing, SchoolPeck, SchoolRoam
    };
    bool away_from_school() const { return behavior_ == Behavior::SchoolPeck || behavior_ == Behavior::SchoolRoam; }
    bool target_facing_right() const { return turn_duration > 0.0f ? turn_to_right : facing_right; }
    Vec flee_origin{};
    Vec maneuver_target_{};
    std::array<float, 3> eel_lean_{};
    float behavior_delay_{};
    float behavior_age_{};
    float school_break_duration_{};
    float behavior_start_angle_{};
    float orbit_start_radius_{};
    float peck_time_{};
    Behavior behavior_ = Behavior::None;
    uint8_t behavior_partner_ = UINT8_MAX;
    uint8_t breath_bubbles_{};
    uint16_t territory_residents_{};
    Vec spacing_push_{};
    Vec overlap_shift_{};
    float overlap_brake_{};
    uint32_t food_target_{};
    bool overlap_dimmed_{};
    bool clock_dimmed_{};
    bool clock_crossing_passage_{};
    float dim_level_{};
    float clock_zone_time_{};
    float clock_crossing_exit_x_{};
    double born_at = -1.0;
    float state_age{};
    float state_limit{};
    float animation_time{};
    float tail_time{};
    float trail_distance_{};
    float shown_scale_{};
    bool neon_evo_{};
    uint8_t trail_count_{};
    float swim_heading{};
    float fullness{};
    float eel_extension_ = 1.0f;
    float eel_hold_time_{};
    float stroke_phase{};
    float stroke_period = 1.4f;
    float thrust{};
    float turn_age{};
    float turn_duration{};
    float reverse_heading_age_{};
    static constexpr float kKnockFlashSeconds = 0.15f;
    float knock_flash_time_{};
    float startle_delay = -1.0f;
    float wall_turn_side = 1.0f;
    float weed_rest_cooldown{};
    float rest_fraction{};
    float rest_side{};
    size_t rest_weed{};
    uint32_t wander_seed{};
    float transit_x_{};
    float transit_age_{};
    bool facing_right{};
    bool turn_to_right{};
    bool wall_contact{};
    bool hiding_at_weed{};
    bool arriving_{};
};

struct Seaweed {
    Vec base{};
    float height{};
    float phase{};
    bool front{};

private:
    friend class Ecosystem;
    float overgrown_seconds{};
    float rate_per_hour{};
    float max_ratio{};
    float growth_limit_fraction{};
    float bend{};
    float bend_y{};
};

struct Particle {
    Vec position{};
    ParticleKind kind{};
    const char* glyph{};
    float age{};
    float life{};
    uint8_t variant{};
    bool gold{};

    float opacity() const;
    float twinkle_phase() const { return phase; }

private:
    friend class Ecosystem;
    Vec velocity{};
    uint32_t food_ticket_{};
    float phase{};
    float drift_speed{};
    float floor_life{};
    enum class FoodPreview : uint8_t { None, Cancellable, Prism };
    FoodPreview food_preview{};
};

struct Ripple {
    static constexpr int ring_count = 3;
    static constexpr float ring_seconds = 0.8f;
    static constexpr float ring_interval = 0.12f;
    Vec position{};
    float age{};
};

inline constexpr uint32_t kFishReleaseConfirmationAge = 24 * 60 * 60;
inline constexpr size_t kMaxFish = 16;
inline constexpr size_t kMaxWeeds = 12;
inline constexpr size_t kMaxPrismWeeds = 3;
inline constexpr float kMaximumWeedHeight = 0.70f;
inline constexpr std::array<float, kMaxPrismWeeds> kPrismStarterWeedHeights{0.34f, 0.46f, 0.40f};

struct FishSave {
    uint64_t birth_unix_seconds{};
    Genes genes{};
    uint32_t feed_count{};
    uint32_t age_seconds{};
    uint8_t species{};
    uint8_t personality{};
};

struct EcosystemSave {
    std::array<FishSave, kMaxFish> fish{};
    std::array<float, kMaxWeeds> weed_heights{};
    std::array<float, kMaxPrismWeeds> prism_weed_heights = kPrismStarterWeedHeights;
    uint32_t points{};
    uint32_t running_seconds{};
    uint32_t seconds_since_feed{};
    uint32_t local_day{};
    uint32_t today_feed_count{};
    uint16_t unlocked_mask{};
    uint8_t fish_count{};
    uint8_t weed_count{};
    uint8_t prism_weed_count = kMaxPrismWeeds;
    std::array<uint8_t, kMaxWeeds> weed_traits{};
    std::array<uint8_t, kMaxPrismWeeds> prism_weed_traits{};
    uint8_t has_weed_traits{};
    uint8_t has_round_weed_traits{};
};

enum class Daypart { Day, Dusk, Night };

class Ecosystem {
public:
    using BoundaryCallback = void (*)(Fish* fish, EdgeSide side);

    bool init(const BoardProfile& profile, Rect viewport, uint32_t seed,
              const EcosystemSave* saved = nullptr, Vec character_cell = {});
    void set_viewport(Rect viewport);
    void set_boundary_callback(BoundaryCallback callback) { on_fish_boundary_exit = callback; }
    void step(float dt);
    void preview_feed(Vec position, int64_t pending_until);
    void preview_prism_feed(int64_t now);
    Vec scattered_feed_point(float y);
    void cancel_pending_feed();
    void confirm_feed_if_due(int64_t now);
    void knock(Vec position);
    void knock_center();
    void companion_feed();
    void console_feed();
    void set_companion_busy(std::optional<float> intensity) { companion_busy_ = intensity; }
    void trim(Vec from, Vec to);
    void trim_weeds(bool award_points);
    void set_clock_visible(bool visible) { clock_visible_ = visible; }
    void set_prism_clock(std::optional<Rect> band) { prism_clock_ = band; }
    void set_daypart(Daypart daypart) { daypart_ = daypart; }
    Daypart daypart() const { return daypart_; }
    bool night() const { return daypart_ == Daypart::Night; }
    void set_local_day(uint32_t day, bool offset_changed = false);
    void reset_today_feed_count() { today_feed_count_ = 0; }
    void set_wall_clock(uint64_t unix_seconds);
    void announce_hour();

    bool unlock(SpeciesId species);
    bool add_fish(SpeciesId species) { return stock_fish(species) == FishStock::Available; }
    FishStock fish_stock(SpeciesId species) const;
    FishStock stock_fish(SpeciesId species);
    static unsigned fish_stock_cost(SpeciesId species);
    static void format_fish_stock(FishStock result, SpeciesId species, char* buffer, size_t size,
                                  Translation tr = {Language::Chinese});
    const Fish* newest_fish(SpeciesId species) const;
    bool remove_fish(size_t index);
    bool depart_fish(size_t index);
    FishCapacity fish_capacity_for(SpeciesId species) const;
    unsigned fish_capacity_used() const;
    void format_fish_capacity(char* buffer, size_t size) const;
    bool add_weed();
    bool remove_weed(size_t index);

    bool unlocked(SpeciesId species) const;
    uint32_t points() const { return points_; }
    uint32_t today_feed_count() const { return today_feed_count_; }
    uint32_t urgent_revision() const { return urgent_revision_; }
    unsigned running_seconds() const { return running_seconds_; }
    float fraction_of_second() const { return static_cast<float>(second_accumulator_); }
    double elapsed() const { return elapsed_; }
    Rect viewport() const { return viewport_; }
    Rect water_bounds() const { return water_; }
    float eel_scale() const { return garden_eel_scale(character_cell_.x); }
    float floor_at(float x) const;
    Vec weed_point(const Seaweed& weed, float fraction) const;
    std::span<const Fish> fish() const { return {fish_.data(), fish_count_}; }
    std::span<const Seaweed> weeds() const;
    size_t weed_capacity() const;
    float weed_density() const;
    std::span<const Particle> particles() const { return {particles_.data(), particle_count_}; }
    std::span<const Ripple> ripples() const { return {ripples_.data(), ripple_count_}; }
    const Fish* cameo() const { return cameo_active_ ? &cameo_ : nullptr; }
    float cameo_opacity() const { return cameo_opacity_; }
    std::span<const Fish> departing() const { return {departing_.data(), departing_count_}; }
    EcosystemSave save() const;

private:
    friend struct SchoolEdgeTest;
    friend struct CrowdMotionTest;
    friend struct NeonEvoTest;
    friend struct GrowthTest;
    static constexpr size_t kMaxParticles = 160;
    static constexpr size_t kMaxRipples = 4;
    static constexpr size_t kMaxDeparting = 4;

    void update_water_bounds();
    void reset_default();
    bool restore(const EcosystemSave& saved);
    void spawn_fish(SpeciesId species, bool arrive = false);
    float transit_exit_x(const Fish& fish, bool right) const;
    bool tick_transit(Fish& fish, float dt);
    void tick_departing(float dt);
    Seaweed create_weed(float relative_height);
    Seaweed restore_weed(float relative_height, uint8_t traits, bool has_traits);
    void position_weeds();
    bool prism_weed_bed() const;
    std::span<Seaweed> active_weeds();
    bool cut_weed(Seaweed& weed, float fraction, bool award_points);
    void add_points(uint32_t points);
    struct School {
        Vec centroid{};
        size_t guide = kMaxFish;
        unsigned members{};
        float clock_clearance{};
        float wall_side{};
    };
    struct ClockClearance {
        float y{};
        bool active{};
    };

    struct SwimIntent {
        Vec desired{};
        float response = 4.5f;
        float school_side{};
        float school_speed{};
        float school_wall_side{};
        bool in_school{};
    };

    float preferred_swim_y(const Fish& fish, Vec extents) const;
    SwimIntent wander(size_t index, float base_speed, float dt, float youth);
    void move_fish(size_t index, SwimIntent intent, float base_speed, float dt, float swim_dt);
    void tick_fish(size_t index, float dt, float swim_dt);
    void tick_garden_eel(Fish& eel, float dt);
    void feed_garden_eel(Fish& eel, float dt);
    Vec garden_eel_head(const Fish& eel, GardenEelLayout layout, unsigned hole) const;
    void finish_behavior(Fish& fish);
    bool fits_water(Vec point, Vec extents) const;
    static bool limits_backward_motion(const Fish& fish);
    static void constrain_horizontal_velocity(Fish& fish);
    void drive_script(Fish& fish, Vec desired, float dt, float response, bool turn = true);
    bool tick_turtle(Fish& fish, Vec extents, float dt);
    bool tick_territory(size_t index, float base_speed, float dt, bool food_noticed);
    bool tick_seahorse(Fish& fish, Vec extents, float dt);
    bool tick_manta(size_t index, float dt);
    bool tick_angler(size_t index, float dt);
    bool tick_orbit(Fish& fish, float dt);
    Vec art_point(const Fish& fish, Vec local) const;
    Vec angler_lure(const Fish& fish) const;
    Particle* food_within(Vec position, float radius, float fullness);
    void eat(Fish& fish, Particle& food, Vec mouth);
    void hide_garden_eels();
    float garden_eel_root(float preferred_x) const;
    void tick_weeds(float dt);
    size_t nearest_weed(const Fish& fish, float radius) const;
    void advance_stroke(Fish& fish, float dt);
    void update_turn(Fish& fish, Vec desired, float base_speed, float dt,
                     bool following_school = false, bool school_wall = false);
    float food_reaction_delay(const Fish& fish, const Particle& food) const;
    static bool allows_overlap(const Fish& first, const Fish& second);
    void resolve_overlaps(float dt);
    void space_crabs();
    School school_of(size_t index) const;
    void schedule_school_break(float dt);
    bool tick_school_break(Fish& fish, float base_speed, float dt);
    using FoodPreview = Particle::FoodPreview;
    struct PendingFeed {
        int64_t until{};
        Vec origin{};
    };

    void preview_feed(Vec position, int64_t pending_until, FoodPreview preview);
    void splash_feed(Vec position, FoodPreview preview = FoodPreview::None);
    void commit_pending_feed(PendingFeed& pending, FoodPreview preview);
    void index_food();
    const char* next_monologue();
    void update_neon_evolution();
    void update_trail(Fish& fish, float start_x, bool was_turning);
    void tick_particles(float dt);
    void check_eggs(float dt);
    void start_cameo(SpeciesId species, Vec position);
    void tick_cameo(float dt, float swim_dt);
    void tick_puffer_cameo(float dt);
    Vec fish_half_extent(const Fish& fish) const;
    float clock_boundary(float x, float half_width = 0.0f) const;
    bool in_clock_zone(Vec center, Vec extents) const;
    bool prism_clock_active() const { return clock_visible_ && prism_clock_.has_value(); }
    bool prism_clock_flat() const;
    float prism_clock_overlap(Vec center, Vec extents) const;
    ClockClearance clock_clearance(const Fish& fish, Vec extents) const;
    float school_radius() const;
    void schedule_clock_crossing(float dt);
    bool start_clock_crossing();
    float clock_crossing_reach(float y, float half_width) const;
    bool tick_clock_crossing(Fish& fish, float base_speed, float dt);
    Vec steer_fish(Fish& fish, Vec desired, float base_speed, float dt) const;
    void confine(Fish& fish) const;
    void confine_round(Fish& fish, Vec extents) const;
    float crawl_left(Vec extents) const;
    float crawl_right(Vec extents) const;
    float food_ceiling_at(float x) const;
    Particle* nearest_food(const Fish& fish);
    Particle* spawn_food(Vec position, uint8_t variant, bool gold);
    Particle* spawn_particle(ParticleKind kind, Vec position, Vec velocity, float life, const char* glyph);
    uint32_t random_u32();
    float random(float min, float max);

    const BoardProfile* profile_{};
    Vec character_cell_{};
    Rect viewport_{};
    Rect water_{};
    std::array<Fish, kMaxFish> fish_{};
    std::array<Seaweed, kMaxWeeds> weeds_{};
    std::array<Seaweed, kMaxPrismWeeds> prism_weeds_{};
    std::array<Particle, kMaxParticles> particles_{};
    std::array<Ripple, kMaxRipples> ripples_{};
    std::array<Vec, kMaxFish> fish_extents_{};
    std::array<uint8_t, kMaxParticles> food_slots_{};
    Fish cameo_{};
    std::array<Fish, kMaxDeparting> departing_{};
    size_t departing_count_{};
    std::array<double, 8> recent_feed_times_{};
    double puffer_ready_at_{};
    Vec puffer_origin_{};
    size_t fish_count_{};
    size_t weed_count_{};
    size_t prism_weed_count_{};
    size_t particle_count_{};
    size_t food_count_{};
    size_t ripple_count_{};
    size_t recent_feed_count_{};
    size_t recent_feed_next_{};
    size_t last_monologue_{};
    uint32_t points_{};
    uint32_t unlocked_mask_{};
    uint32_t urgent_revision_{};
    uint32_t random_state_{};
    uint32_t food_ticket_{};
    uint32_t running_seconds_{};
    uint32_t seconds_since_feed_{};
    uint32_t local_day_{};
    uint32_t today_feed_count_{};
    PendingFeed pending_feed_{};
    PendingFeed prism_feed_{};
    uint64_t wall_clock_at_sync_{};
    double elapsed_at_sync_{};
    double second_accumulator_{};
    double next_submarine_request_{};
    std::optional<float> companion_busy_;
    float companion_bubble_timer_{};
    float bubble_timer_{};
    float cameo_bubble_timer_{};
    float cameo_opacity_{1.0f};
    float weed_sway_phase_{};
    float clock_crossing_timer_{};
    float school_break_timer_{};
    float overlap_pressure_{};
    double elapsed_{};
    enum class PufferCameoPhase { Arriving, Puffed, Leaving };
    PufferCameoPhase puffer_cameo_phase_{PufferCameoPhase::Arriving};
    bool cameo_active_{};
    bool puffer_pending_{};
    bool submarine_pending_{};
    bool clock_visible_{};
    std::optional<Rect> prism_clock_;
    Daypart daypart_ = Daypart::Day;
    BoundaryCallback on_fish_boundary_exit{};
};

}
