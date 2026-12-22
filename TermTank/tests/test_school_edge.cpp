#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../boards/waveshare/amoled_1.75c/board.h"
#include "../boards/waveshare/amoled_2.16/board.h"
#include "core/ecosystem.h"

namespace tt {

struct SchoolEdgeTest {
    static bool run(const BoardProfile& board, uint32_t seed)
    {
        constexpr std::array<Vec, 7> offsets{{
            {-20.0f, 0.0f}, {-14.0f, -24.0f}, {-8.0f, 23.0f}, {0.0f, -47.0f},
            {6.0f, 45.0f}, {14.0f, -18.0f}, {21.0f, 17.0f},
        }};
        constexpr int frames_per_second = 30;
        constexpr float dt = 1.0f / frames_per_second;
        const float base_speed = TT_SPECIES[SPECIES_SILVERFISH].base_speed_px;
        EcosystemSave fixture{};
        fixture.unlocked_mask = (1u << SPECIES_SILVERFISH) | (1u << SPECIES_NEON_TETRA);
        fixture.fish_count = offsets.size();
        for (size_t i = 0; i < offsets.size(); ++i) {
            fixture.fish[i].species = SPECIES_SILVERFISH;
            fixture.fish[i].feed_count = 10;
            fixture.fish[i].personality = 6;
        }

        Ecosystem tank;
        const Rect viewport{0.0f, 0.0f, static_cast<float>(board.ui.ref_width),
                            static_cast<float>(board.ui.ref_height)};
        if (!tank.init(board, viewport, seed, &fixture)) {
            std::fprintf(stderr, "%s seed %u: could not restore the school fixture\n", board.hardware.firmware_slug, seed);
            return false;
        }

        const Rect water = tank.water_bounds();
        for (size_t i = 0; i < offsets.size(); ++i) {
            Fish& fish = tank.fish_[i];
            fish.position = {water.x + water.w - 80.0f + offsets[i].x,
                             water.y + 0.46f * water.h + offsets[i].y};
            fish.velocity = {base_speed, 0.0f};
            fish.swim_heading = 0.0f;
            fish.facing_right = true;
            fish.turn_age = 12.0f;
        }

        int first_contact = -1;
        int all_turned = -1;
        int longest_slow = 0;
        std::array<int, offsets.size()> slow_frames{};
        for (int frame = 0; frame < 20 * frames_per_second; ++frame) {
            tank.step(dt);
            const auto fish = tank.fish();
            if (first_contact < 0 &&
                std::any_of(fish.begin(), fish.end(), [](const Fish& member) { return member.wall_contact; })) {
                first_contact = frame;
            }
            if (first_contact >= 0 && all_turned < 0 &&
                std::none_of(fish.begin(), fish.end(), [](const Fish& member) { return member.faces_right(); })) {
                all_turned = frame;
            }
            for (size_t i = 0; i < fish.size(); ++i) {
                const auto& member = fish[i];
                const bool slow = member.state == FishState::Wander &&
                                  std::hypot(member.velocity.x, member.velocity.y) < 0.18f * base_speed;
                slow_frames[i] = slow ? slow_frames[i] + 1 : 0;
                longest_slow = std::max(longest_slow, slow_frames[i]);
            }
        }
        const int turn_frames = all_turned >= 0 ? all_turned - first_contact : -1;
        const bool passed = turn_frames >= 0 && turn_frames <= 2 * frames_per_second &&
                            longest_slow <= frames_per_second;
        std::printf("%s %s seed %u: first wall frame %d, turn %d frames, slow %d frames\n",
                    passed ? "PASS" : "FAIL", board.hardware.firmware_slug, seed, first_contact, turn_frames, longest_slow);
        return passed;
    }
};

}

int main()
{
    bool passed = true;
    const std::array boards{&tt::boards::amoled_2_16::profile, &tt::boards::amoled_1_75c::profile};
    for (const auto* board : boards) {
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            passed = tt::SchoolEdgeTest::run(*board, seed) && passed;
        }
    }
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
