#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <initializer_list>

#include "../boards/waveshare/amoled_2.16/board.h"
#include "core/ecosystem.h"

namespace tt {

struct NeonEvoTest {
    static void run()
    {
        EcosystemSave fixture{};
        fixture.unlocked_mask = (1u << SPECIES_COUNT) - 1;
        constexpr std::array counts{45u, 50u, 60u, 20u, 20u, 20u, 20u};
        fixture.fish_count = counts.size();
        for (size_t i = 0; i < counts.size(); ++i) {
            fixture.fish[i].species = SPECIES_SILVERFISH;
            fixture.fish[i].feed_count = counts[i];
        }
        Ecosystem tank;
        assert(tank.init(boards::amoled_2_16::profile, {0, 0, 480, 480}, 1, &fixture));
        const auto expect = [&](std::initializer_list<size_t> indices) {
            tank.step(1.0f / 30.0f);
            assert(indices.size() <= 3);
            std::array<bool, SPECIES_COUNT> evolved{};
            const auto fish = tank.fish();
            for (size_t i = 0; i < fish.size(); ++i) {
                const bool active = fish[i].stage() == STAGE_NEON_EVO;
                assert(active == (std::find(indices.begin(), indices.end(), i) != indices.end()));
                if (active) {
                    assert(!evolved[fish[i].species]);
                    evolved[fish[i].species] = true;
                }
            }
        };

        expect({2});
        tank.fish_[1].feed_count = 79;
        expect({2});
        tank.fish_[1].feed_count = 80;
        expect({1});

        tank.spawn_fish(SPECIES_ANGELFISH);
        tank.spawn_fish(SPECIES_MANTA_RAY);
        tank.spawn_fish(SPECIES_JELLYFISH);
        tank.fish_[7].feed_count = 42;
        tank.fish_[8].feed_count = 55;
        tank.fish_[9].feed_count = 48;
        expect({1, 8, 9});
        tank.fish_[7].feed_count = 67;
        expect({1, 8, 9});
        tank.fish_[7].feed_count = 68;
        expect({1, 7, 8});
        assert(tank.remove_fish(8));
        expect({1, 7, 8});

        for (size_t i = 0; i < tank.fish_count_; ++i) {
            tank.fish_[i].feed_count = 39;
        }
        expect({});
        tank.fish_[0].feed_count = tank.fish_[1].feed_count = 40;
        tank.spawn_fish(SPECIES_GARDEN_EEL);
        tank.spawn_fish(SPECIES_ANGLER);
        tank.fish_[9].feed_count = tank.fish_[10].feed_count = 100;
        expect({0});
    }
};

}

int main()
{
    tt::NeonEvoTest::run();
    std::puts("PASS: neon evolution eligibility, per-species and tank limits, and swap margins");
}
