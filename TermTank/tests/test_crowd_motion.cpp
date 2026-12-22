#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../boards/waveshare/amoled_2.16/board.h"
#include "core/ecosystem.h"

namespace tt {

namespace {

constexpr std::array kSpecies{SPECIES_SILVERFISH, SPECIES_SILVERFISH, SPECIES_SILVERFISH, SPECIES_SILVERFISH,
    SPECIES_SILVERFISH, SPECIES_SILVERFISH, SPECIES_SILVERFISH, SPECIES_NEON_TETRA, SPECIES_NEON_TETRA,
    SPECIES_NEON_TETRA, SPECIES_MANTA_RAY, SPECIES_ANGELFISH, SPECIES_ANGLER, SPECIES_PUFFER, SPECIES_CRAB,
    SPECIES_JELLYFISH};
constexpr float kDt = 1.0f / 30.0f;
constexpr int kSeconds = 120;
constexpr uint32_t kSeeds = 6;
constexpr float kBackwardSpeed = 6.0f;

constexpr size_t kMantaIndex = 10;
static_assert(kSpecies[kMantaIndex] == SPECIES_MANTA_RAY);

float squared(Vec v) { return v.x * v.x + v.y * v.y; }

bool init_crowd(Ecosystem& tank, uint32_t seed, bool manta_evolved)
{
    const auto& board = boards::amoled_2_16::profile;
    EcosystemSave save{};
    save.unlocked_mask = (1u << SPECIES_COUNT) - 1u;
    save.fish_count = kSpecies.size();
    for (size_t i = 0; i < kSpecies.size(); ++i) {
        save.fish[i].species = kSpecies[i];
        save.fish[i].feed_count = manta_evolved && i == kMantaIndex ? 60 : 12;
        save.fish[i].personality = static_cast<uint8_t>(i % 8);
    }
    const Rect viewport{0, 0, float(board.ui.ref_width), float(board.ui.ref_height)};
    if (!tank.init(board, viewport, seed, &save)) {
        std::fprintf(stderr, "seed %u: fixture rejected\n", seed);
        return false;
    }
    return true;
}

}

struct CrowdMotionTest {
    static float forward_distance(const Fish& fish, Vec before)
    {
        const float dx = fish.position.x - before.x;
        const float horizontal = fish.faces_right() ? dx : -dx;
        if (fish.behavior_ != Fish::Behavior::MantaFlip) {
            return horizontal;
        }
        return horizontal * std::cos(fish.pitch) + (fish.position.y - before.y) * std::sin(fish.pitch);
    }

    static bool manta_flip(bool right)
    {
        Ecosystem tank;
        if (!init_crowd(tank, 1, false)) {
            return false;
        }
        tank.fish_[0] = tank.fish_[kMantaIndex];
        tank.fish_count_ = 1;
        auto& fish = tank.fish_[0];
        fish.position = {240, 240};
        fish.facing_right = right;
        fish.behavior_delay_ = 0;
        tank.step(kDt);
        if (fish.behavior_ != Fish::Behavior::MantaFlip) {
            return false;
        }
        for (int frame = 0; frame < 60; ++frame) {
            const auto before = fish.position;
            tank.step(kDt);
            if (fish.behavior_ != Fish::Behavior::MantaFlip) {
                return true;
            }
            if (forward_distance(fish, before) <= 0) {
                std::fprintf(stderr, "Manta flip facing %s moved tail-first at frame %d\n",
                             right ? "right" : "left", frame);
                return false;
            }
        }
        return false;
    }

    static bool motion()
    {
        double frames = 0, backward = 0, via_shift = 0, via_velocity = 0, pushed = 0, shifted = 0, dimmed = 0;
        int short_runs = 0, long_runs = 0;
        std::array<int, SPECIES_COUNT> runs_by_species{};
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            Ecosystem tank;
            if (!init_crowd(tank, seed, false)) {
                return false;
            }
            std::array<int, kMaxFish> run{};
            for (int frame = 0; frame < kSeconds * 30; ++frame) {
                std::array<Vec, kMaxFish> before{};
                std::array<bool, kMaxFish> right{};
                std::array<bool, kMaxFish> steady{};
                for (size_t i = 0; i < tank.fish_count_; ++i) {
                    before[i] = tank.fish_[i].position;
                    right[i] = tank.fish_[i].facing_right;
                    steady[i] = tank.fish_[i].turn_duration == 0.0f;
                }
                tank.step(kDt);
                for (size_t i = 0; i < tank.fish_count_; ++i) {
                    const Fish& fish = tank.fish_[i];
                    pushed += squared(fish.spacing_push_) > 0.0025f;
                    shifted += squared(fish.overlap_shift_) > 0.0001f;
                    dimmed += fish.overlap_dimmed_;
                    if (!TT_SPECIES[fish.species].directional || fish.species == SPECIES_CRAB) {
                        continue;
                    }
                    const float side = right[i] ? 1.0f : -1.0f;
                    const float speed = forward_distance(fish, before[i]) / kDt;
                    ++frames;
                    if (steady[i] && fish.facing_right == right[i] && speed < -kBackwardSpeed) {
                        ++backward;
                        via_shift += fish.overlap_shift_.x * side < -0.05f;
                        via_velocity += fish.velocity.x * side < -3.0f;
                        if (run[i]++ == 0) {
                            ++runs_by_species[fish.species];
                        }
                    } else {
                        short_runs += run[i] >= 3;
                        long_runs += run[i] >= 15;
                        run[i] = 0;
                    }
                }
            }
        }
        std::printf("backward %.2f%% of directional fish-frames (overlap shift %.0f%%, velocity %.0f%%)\n",
                    100 * backward / frames, backward ? 100 * via_shift / backward : 0.0,
                    backward ? 100 * via_velocity / backward : 0.0);
        std::printf("backward runs >=0.1 s %d, >=0.5 s %d\n", short_runs, long_runs);
        std::printf("fish-frames pushed %.0f, shifted %.0f, dimmed %.0f\n", pushed, shifted, dimmed);
        for (int s = 0; s < SPECIES_COUNT; ++s) {
            if (runs_by_species[s]) {
                std::printf("  %s %d\n", TT_SPECIES[s].name_en, runs_by_species[s]);
            }
        }
        const bool passed = 100 * backward / frames < 0.5 && long_runs == 0 && dimmed <= 4480;
        std::printf("crowd limits: %s\n", passed ? "PASS" : "FAIL");
        return passed;
    }

    static bool trail()
    {
        size_t emitted = 0;
        size_t clearance_checks = 0;
        size_t motion_errors = 0;
        size_t side_errors = 0;
        size_t clearance_errors = 0;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            Ecosystem tank;
            if (!init_crowd(tank, seed, true)) {
                return false;
            }
            const Fish& manta = tank.fish_[kMantaIndex];
            for (int frame = 0; frame < kSeconds * 30; ++frame) {
                const float start_x = manta.position.x;
                const bool was_turning = manta.turn_duration > 0.0f;
                tank.step(kDt);
                const float side = manta.facing_right ? 1.0f : -1.0f;
                const float forward = (manta.position.x - start_x) * side;
                const Vec half = tank.fish_half_extent(manta);
                const float core_x = manta.position.x + side * 0.30f * half.x;
                for (const auto& particle : tank.particles()) {
                    if (particle.kind != ParticleKind::Trail) {
                        continue;
                    }
                    if (particle.age == 0.0f) {
                        ++emitted;
                        motion_errors += was_turning || manta.turn_duration > 0.0f || forward <= 0.0f;
                        side_errors += (particle.position.x - manta.position.x) * side >= 0.0f;
                    }
                    if (particle.age <= 0.3f + 1e-6f) {
                        ++clearance_checks;
                        clearance_errors += std::abs(particle.position.x - core_x) < 0.45f * half.x &&
                                            std::abs(particle.position.y - manta.position.y) < 0.50f * half.y;
                    }
                }
            }
        }
        const bool passed = emitted > 0 && motion_errors == 0 && side_errors == 0 && clearance_errors == 0;
        std::printf("trail: %zu emitted, %zu motion errors, %zu tail-side errors, %zu clearance errors in %zu checks: %s\n",
                    emitted, motion_errors, side_errors, clearance_errors, clearance_checks, passed ? "PASS" : "FAIL");
        return passed;
    }
};

}

int main()
{
    const bool motion = tt::CrowdMotionTest::motion();
    const bool trail = tt::CrowdMotionTest::trail();
    const bool flips = tt::CrowdMotionTest::manta_flip(false) && tt::CrowdMotionTest::manta_flip(true);
    return motion && trail && flips ? EXIT_SUCCESS : EXIT_FAILURE;
}
