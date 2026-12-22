#pragma once
#include <stdint.h>

namespace Scene {
constexpr int Side = 240, BaseSnow = 115, MaxSnow = 350;
void begin(uint16_t *pixels);
// Rebind the RGB565 frame buffer without resetting scene state (for double buffering).
void setBuffer(uint16_t *pixels);
int snowfallBurst(int centerX);
uint32_t landedSnow();
void frame(float dt, float tilt);
int flakeCount();
uint32_t caughtInAir();
uint32_t caughtOnGround();
void startBlizzard(int sign);
bool droppingStocking();
int lastGiftX();
} // namespace Scene
