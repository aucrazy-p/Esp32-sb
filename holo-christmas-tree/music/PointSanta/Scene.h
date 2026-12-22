#pragma once
#include <stdint.h>

namespace Scene {
constexpr int Side = 240, BaseSnow = 115, MaxSnow = 350;
void begin(uint16_t *pixels);
int snowfallBurst(int centerX);
uint32_t landedSnow();
void frame(float dt, float tilt);
float sledX();
int flakeCount();
uint32_t caughtInAir();
uint32_t caughtOnGround();
void startBlizzard(int sign);
bool droppingStocking();
int lastGiftX();
} // namespace Scene
