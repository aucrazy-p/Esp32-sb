#pragma once
#include <stdint.h>

namespace SceneArt {
void drawGift(uint16_t *pixels, int x, int y, bool sock, int pose, int opacity);
int poseAt(bool surprised,float seconds);
void drawSanta(uint16_t *pixels, int x, int y, int direction, bool surprised, float seconds);
} // namespace SceneArt
