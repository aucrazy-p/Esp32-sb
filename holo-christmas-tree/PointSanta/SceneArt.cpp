#include "SceneArt.h"
#include "ArtData.h"
namespace SceneArt {
namespace {
constexpr int Side = 240;
constexpr float Tau = 6.28318530718f;
inline void blend(uint16_t &dst, uint16_t src, int alpha) {
  if (alpha < 4)
    return;
  if (alpha >= 252) {
    dst = src;
    return;
  }
  const int a = (alpha + 4) >> 3, b = 32 - a;
  int r = ((src >> 11) * a + (dst >> 11) * b + 16) >> 5;
  int g = (((src >> 5) & 63) * a + ((dst >> 5) & 63) * b + 16) >> 5;
  int blue = ((src & 31) * a + (dst & 31) * b + 16) >> 5;
  dst = (r << 11) | (g << 5) | blue;
}
} // namespace

int poseAt(bool surprised,float seconds){
  return surprised ? 1 + ((int)(seconds * (13.f * 8 / Tau)) & 7) : 0;
}
void drawSanta(uint16_t *pixels, int x, int y, int direction, bool surprised, float seconds) {
  constexpr int W = Art::SpriteW, H = Art::SpriteH;
  const int pose=poseAt(surprised,seconds);
  for (int j = 0; j < H; ++j) {
    int py = y - 42 + j;
    if ((unsigned)py >= Side)
      continue;
    for (int i = 0; i < W; ++i) {
      int dx = i - 26, px = x + (direction > 0 ? dx : -dx - 1);
      if ((unsigned)px >= Side)
        continue;
      int offset = pose * W * H + j * W + i;
      blend(pixels[py * Side + px], Art::santaColors[offset], Art::santaAlpha[offset]);
    }
  }
}
void drawGift(uint16_t *pixels,int x,int y,bool sock,int pose,int opacity) {
  constexpr int W=Art::GiftSide;
  int index=(pose+(sock?Art::GiftAngles:0))*W*W;
  for(int row=0;row<W;++row)
    for(int col=0;col<W;++col,++index) {
      int px=x-W/2+col, py=y-W/2+row;
      if((unsigned)px<Side && (unsigned)py<Side)
        blend(pixels[py*Side+px], Art::giftColors[index],Art::giftAlpha[index]*opacity/255);
    }
}
} // namespace SceneArt
