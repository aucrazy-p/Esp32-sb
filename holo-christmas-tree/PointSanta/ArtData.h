#pragma once
#include <stdint.h>
namespace Art {
struct Point {int16_t x,y,z; uint8_t power,phase,exposure;};
extern const Point leaves[4800], ornaments[35], trunk[110], ribbon[701];
constexpr int SpriteW=52, SpriteH=47, GiftSide=20, GiftAngles=13;
extern const uint16_t background[], santaColors[], giftColors[];
extern const uint8_t santaAlpha[], giftAlpha[];
}
