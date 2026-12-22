#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../boards/waveshare/amoled_2.16/board.h"
#include "core/ecosystem.h"
#include "render/creatures.h"

namespace tt {

struct GrowthTest {
    static void run()
    {
        const auto& board = boards::amoled_2_16::profile;
        const Rect viewport{0, 0, 480, 480};
        EcosystemSave fixture{};
        fixture.unlocked_mask = (1u << SPECIES_COUNT) - 1;
        fixture.fish_count = 3;
        fixture.fish[0].species = SPECIES_TURTLE;
        fixture.fish[0].feed_count = 4;
        fixture.fish[1].species = SPECIES_ANGELFISH;
        fixture.fish[1].feed_count = 6;
        fixture.fish[2].species = SPECIES_PUFFER;
        fixture.fish[2].feed_count = 10;
        Ecosystem tank;
        assert(tank.init(board, viewport, 1, &fixture));
        constexpr float dt = 1.0f / 30.0f;
        tank.step(dt);
        auto& turtle = tank.fish_[0];
        const float initial = turtle.body_scale();
        Particle food{};
        tank.eat(turtle, food, turtle.position);
        assert(turtle.feed_count == 5);
        const float target = turtle.target_body_scale();
        const float change = target - initial;
        assert(change > 0.0f);
        for (int frame = 0; frame < 3; ++frame) {
            tank.step(dt);
        }
        const float fraction = (turtle.body_scale() - initial) / change;
        assert(fraction > 0.0f && fraction < 0.30f);

        const auto snapshot = tank.save();
        Ecosystem restored;
        assert(restored.init(board, viewport, 2, &snapshot));
        restored.step(dt);
        for (const Fish& fish : restored.fish()) {
            assert(fish.body_scale() == fish.target_body_scale());
        }
        for (int frame = 3; frame < 60; ++frame) {
            tank.step(dt);
        }
        const float remaining = std::abs(turtle.body_scale() - target) / change;
        assert(remaining < 0.02f);
        std::printf("PASS: growth %.2f%% after 0.1 s, %.2f%% remaining after 2 s, immediate restored sizes\n",
                    fraction * 100.0f, remaining * 100.0f);
    }
};

bool check_bounds()
{
    struct Specimen {
        SpeciesId species;
        std::array<Pixels, 3> sizes;
    };
    const Specimen specimens[]{
        {SPECIES_ANGELFISH, {{{31, 58}, {35, 71}, {42, 84}}}},
        {SPECIES_MANTA_RAY, {{{64, 43}, {83, 56}, {101, 69}}}},
        {SPECIES_CRAB, {{{35, 26}, {40, 31}, {48, 37}}}},
        {SPECIES_JELLYFISH, {{{30, 43}, {38, 55}, {46, 67}}}},
        {SPECIES_TURTLE, {{{43, 23}, {56, 30}, {69, 37}}}},
        {SPECIES_PUFFER, {{{44, 28}, {48, 30}, {54, 34}}}},
        {SPECIES_SEAHORSE, {{{23, 36}, {29, 46}, {35, 56}}}},
        {SPECIES_ANGLER, {{{47, 26}, {59, 32}, {70, 39}}}},
    };
    constexpr int side = 160;
    std::array<uint16_t, side * side> pixels{};
    Canvas canvas(pixels.data(), side, side);
    const float unit = Canvas::advance('o', FontFace::EcoLarge);
    assert(unit == 12.0f);
    bool passed = true;
    for (const auto& specimen : specimens) {
        Fish fish;
        fish.species = specimen.species;
        for (size_t stage = 0; stage < specimen.sizes.size(); ++stage) {
            fish.feed_count = 5 * stage;
            canvas.clear(0);
            draw_creature(canvas, specimen.species,
                          {.center = {side / 2, side / 2}, .unit = unit,
                           .size = fish.body_scale(), .time = 0.85f, .body_stage = fish.body_stage()},
                          {0xffff, 0xffff, 0xffff, 0xffff}, FontFace::EcoLarge, false);
            int left = side, top = side, right = -1, bottom = -1;
            for (int y = 0; y < side; ++y) {
                for (int x = 0; x < side; ++x) {
                    if (pixels[y * side + x] != 0) {
                        left = std::min(left, x);
                        top = std::min(top, y);
                        right = std::max(right, x);
                        bottom = std::max(bottom, y);
                    }
                }
            }
            const Pixels size{right - left + 1, bottom - top + 1};
            const Pixels expected = specimen.sizes[stage];
            const bool matches = std::abs(size.x - expected.x) <= 2 && std::abs(size.y - expected.y) <= 2;
            std::printf("%s %s %zu: %d x %d (expected %d x %d)\n", matches ? "PASS" : "FAIL",
                        TT_SPECIES[specimen.species].name_en, stage, size.x, size.y, expected.x, expected.y);
            passed &= matches;
        }
    }
    return passed;
}

}

int main()
{
    tt::GrowthTest::run();
    return tt::check_bounds() ? 0 : 1;
}
