#include "Scene.h"
#include "SceneArt.h"
#include "ArtData.h"
#include <algorithm>
#include <math.h>
#include <string.h>

namespace Scene {
namespace {
constexpr float Tau = 6.28318530718f;
constexpr int W = Side;
uint16_t *out;
float timeS, panicTime, cs, sn;
uint32_t seed = 924;
float rnd() {
  seed = seed * 1664525u + 1013904223u;
  return (seed >> 8) * (1.f / 16777216.f);
}
float clamp(float v, float lo, float hi) { return fminf(hi, fmaxf(lo, v)); }
uint16_t rgb(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3); }
uint16_t palette[4][256];
enum Ink { Jade, Gold, Ice, Pale };
float wave[256];
float oscillate(int phase) { return wave[phase & 255]; }

void add(int x, int y, uint16_t c) {
  if ((unsigned)x >= W || (unsigned)y >= W)
    return;
  uint16_t &d = out[y * W + x];
  int r = (d >> 11) + (c >> 11), g = ((d >> 5) & 63) + ((c >> 5) & 63), b = (d & 31) + (c & 31);
  d = ((r < 32 ? r : 31) << 11) | ((g < 64 ? g : 63) << 5) | (b < 32 ? b : 31);
}
void light(int x, int y, Ink ink, int level) {
  if (level > 0)
    add(x, y, palette[ink][level < 256 ? level : 255]);
}
// Subpixel emission keeps the thin rotating edges from jumping a pixel.
void dot(float x, float y, Ink ink, int level) {
  int ix = (int)floorf(x), iy = (int)floorf(y);
  float fx = x - ix, fy = y - iy;
  int upper = (int)(level * (1 - fy)), lower = level - upper;
  int a = (int)(upper * fx), b = (int)(lower * fx);
  light(ix, iy, ink, upper - a);
  light(ix + 1, iy, ink, a);
  light(ix, iy + 1, ink, lower - b);
  light(ix + 1, iy + 1, ink, b);
}
void halo(int x, int y, int radius, int level) {
  for (int j = -radius; j <= radius; ++j)
    for (int i = -radius; i <= radius; ++i) {
      float u = 1 - (i * i + j * j) / (float)(radius * radius);
      if (u > 0)
        light(x + i, y + j, Gold, (int)(level * u * u * u * u));
    }
}
void star(int x, int y, int size, int level) {
  halo(x, y, size * 2, level / 4);
  for (int i = 1; i <= size; ++i) {
    int v = level * (size + 1 - i) / (size + 1);
    light(x + i, y, Pale, v);
    light(x - i, y, Pale, v);
    light(x, y + i, Pale, v);
    light(x, y - i, Pale, v);
    if (i <= size / 2) {
      light(x + i, y + i, Gold, v / 2);
      light(x - i, y - i, Gold, v / 2);
      light(x - i, y + i, Gold, v / 2);
      light(x + i, y - i, Gold, v / 2);
    }
  }
  light(x, y, Pale, 255);
}

struct ScreenPoint {
  float x, y, d;
};
ScreenPoint project(const Art::Point &p) {
  float rx = (p.x * cs - p.z * sn) / 64, rz = (p.x * sn + p.z * cs) / 64;
  float s = 350 / (350 - rz);
  return {120 + rx * s, 110 + (p.y / 64.f - 110) * s + rz * .06f, (rz + 90) / 180};
}
void drawRibbon(bool front, int phase) {
  for (int i = 0; i <= 700; ++i) {
    auto q = project(Art::ribbon[i]);
    if ((q.d > .5f) != front)
      continue;
    int v = (int)((.35f + .65f * q.d) * (.85f + .15f * oscillate(i * 3 - phase)) * 225);
    dot(q.x, q.y, Gold, v);
    dot(q.x, q.y, Pale, v * 2 / 3);
    int x = (int)lroundf(q.x), y = (int)lroundf(q.y);
    light(x + 1, y, Gold, v / 9);
    light(x - 1, y, Gold, v / 9);
    light(x, y + 1, Gold, v / 8);
    light(x, y - 1, Gold, v / 8);
    if (front && i % 61 == 0)
      star(x, y, 2, v);
  }
}
// Lookup stamps keep the glow around bright foliage separate from its sharp core.
constexpr int GlowRadius=5, GlowSide=2*GlowRadius+1;
uint16_t glows[8][GlowSide*GlowSide];
void makeGlows() {
  for(int n=0;n<8;++n) {
    const float radius=2.3f+n*.5f;
    for(int y=-GlowRadius;y<=GlowRadius;++y)
      for(int x=-GlowRadius;x<=GlowRadius;++x) {
        float t=fmaxf(0,1-sqrtf(x*x+y*y)/radius);
        float a=(.28f+.06f*n)*.56f*t*t*t;
        glows[n][(y+GlowRadius)*GlowSide+x+GlowRadius]=rgb(48*a,255*a,146*a);
      }
  }
}
void tree() {
  int phase=(int)(timeS*81.49f);
  for(const auto &p:Art::trunk) {
    auto q=project(p);
    dot(q.x,q.y,Gold,q.d>.5f?174:108);
  }
  drawRibbon(false,phase);
  for(const auto &p:Art::leaves) {
    auto q=project(p);
    const float exp=p.exposure/255.f;
    float power=(.16f+p.power*(1.1f/255))*(.28f+.99f*q.d)*exp;
    int level=std::min(15,(int)(19*power*(.94f+.06f*oscillate(phase+p.phase))));
    int x=(int)(q.x+.5f), y=(int)(q.y+.5f);
    if(level>=8) {
      const uint16_t *stamp=glows[level-8];
      // All projected foliage lies at least one full stamp inside the panel.
      for(int row=-GlowRadius;row<=GlowRadius;++row)
        for(int col=-GlowRadius;col<=GlowRadius;++col) {
          uint16_t c=*stamp++;
          if(c)add(x+col,y+row,c);
        }
    }
    dot(q.x,q.y,Jade,(int)((56+13*level)*(.63f+.55f*q.d)));
    if(level>=13)light(x,y,Ice,62);
  }
  for(const auto &p:Art::ornaments) {
    auto q=project(p);
    if(q.d>.53f)dot(q.x,q.y,Pale,215);
  }
  drawRibbon(true,phase);
  star(120,26,6,168);
  star(120,203,3,188);
}

struct Flake {
  float x, y, speed;
  uint8_t phase, brightness;
  bool local;
  float pathX, drift, flutterRate, flutterWidth;
};
Flake flakes[MaxSnow];
int active = BaseSnow;
constexpr int BurstSize = 80;
constexpr int centers[] = {54, 120, 186};
int nextShower=0,waitingShowers=0;
uint32_t localLandings=0;

float bank[W], nextBank[W], restingBank[W];
float sled = 120, velocity = 0;
int direction = 1;
// When the board is mounted under a prism cover (no tilt, no touch), each gift
// burst sends Santa chasing the falling gift, then gently returns to center.
int autoGiftSlot = -1;
float autoGoalX = 120, autoHoldUntil = 0, autoReturnUntil = 0;
struct Spray {
  float x, y, vx, vy, life;
};
Spray spray[48];
int sprayIndex;
float sprayRemainder;
int indexAt(float x) { return (int)clamp(x, 0, W - 1); }
float ground(float x) { return W - bank[indexAt(x)]; }
Flake fresh(float y, float x) {
  return {x, y, 9 + rnd() * 26, (uint8_t)(rnd() * 256), (uint8_t)(65 + rnd() * 175), false, 0, 0, 0, 0};
}
struct Gift {
  float x,y,vy,age,angle,phase;
  float origin,lo,hi;
  bool sock;
  int owed;
};
// Only airborne items occupy the flight pool. Landed items at the same LCD
// pixel and of the same kind overlap exactly and share one drawing.
uint32_t onGround[W][2]={},airPickups=0,groundPickups=0;
Gift gifts[64];
int giftSlot=0;
bool secondInPair=false,lastSock=false;
float stormLeft=0,wind=0;
int windDirection=1;
// Shuffle four subranges per recognized lane so a short run of taps spreads out.
struct DropBand {
  int lo,hi;
  int order[4]={0,1,2,3};
  int next=4;
  float sample() {
    if(next==4){
      for(int i=3;i>0;--i)std::swap(order[i],order[(int)(rnd()*(i+1))]);
      next=0;
    }
    return lo+(hi-lo)*(order[next++]+rnd())*.25f;
  }
  DropBand(int l,int h):lo(l),hi(h){}
};
DropBand bands[3]={{9,79},{80,159},{160,231}};
void dropGift(int lane) {
  lastSock=secondInPair?!lastSock:rnd()<.5f;
  secondInPair=!secondInPair;
  DropBand &band=bands[lane];
  const float x=band.sample();
  waitingShowers-=gifts[giftSlot].owed;
  gifts[giftSlot]={x,3,22,.001f,(rnd()-.5f)*.36f,rnd()*Tau,x,(float)band.lo,(float)band.hi,lastSock,0};
  giftSlot=(giftSlot+1)%64;
}
float mirrorX(float x) {
  const float edge=W-1, period=2*edge;
  float u=fmodf(fabsf(x),period);
  return u<=edge ? u : period-u;
}
void giveDrift(Flake &f,float x) {
  f.pathX=x;
  f.drift=(rnd()-.5f)*9;
  f.flutterRate=.7f+1.25f*rnd();
  f.flutterWidth=6+8*rnd();
}
Flake localFlake(int index) {
  float path=gifts[index].x+(rnd()*2-1)*24+(rnd()*2-1)*12;
  Flake f=fresh(rnd()*68-32,mirrorX(path));
  f.speed=17+39*rnd();
  f.local=true;
  giveDrift(f,path);
  return f;
}
// Allocate newly freed places across outstanding airborne gifts. A new tap
// gets first chance at the next landing; existing flakes never restart.
int nextGift() {
  if(!waitingShowers)return -1;
  for(int n=0;n<64;++n){
    const int i=(nextShower+n)%64;
    Gift &gift=gifts[i];
    if(!gift.owed)continue;
    if(gift.age==0){waitingShowers-=gift.owed;gift.owed=0;continue;}
    --gift.owed;--waitingShowers;nextShower=(i+1)%64;return i;
  }
  return -1;
}
// Positions are gift centers relative to the Santa sprite's ground anchor.
bool overlapsGift(int dx,int dy,int direction,int santaPose,bool sock,int giftPose) {
  constexpr int W=Art::GiftSide;
  int firstRow=dy+42-W/2;
  if(firstRow>=Art::SpriteH || firstRow+W<=0 || abs(dx)>=W/2+26)return false;
  const uint8_t *item=Art::giftAlpha+(giftPose+(sock?Art::GiftAngles:0))*W*W;
  const uint8_t *actor=Art::santaAlpha+santaPose*Art::SpriteW*Art::SpriteH;
  for(int row=0;row<W;++row) {
    int sy=firstRow+row;
    if((unsigned)sy>=Art::SpriteH)continue;
    for(int col=0;col<W;++col) {
      int offset=dx+col-W/2;
      int sx=direction>0?26+offset:25-offset;
      if((unsigned)sx<Art::SpriteW && item[row*W+col]>=96 && actor[sy*Art::SpriteW+sx]>=96)return true;
    }
  }
  return false;
}
bool caught(float x0,float y0,float x1,float y1,int direction,int santaPose,bool sock,int giftPose) {
  if(fminf(x0,x1)>36 || fmaxf(x0,x1)<-36 || fmaxf(y0,y1)<-52 || fminf(y0,y1)>15)return false;
  const int steps=(int)fmaxf(1,ceilf(fmaxf(fabsf(x1-x0),fabsf(y1-y0))));
  for(int i=0;i<=steps;++i) {
    const float t=(float)i/steps;
    if(overlapsGift(lroundf(x0+(x1-x0)*t),lroundf(y0+(y1-y0)*t),direction,santaPose,sock,giftPose))return true;
  }
  return false;
}
void updateGifts(float dt,float tilt,float oldSled) {
  const int pose=SceneArt::poseAt(panicTime>0,timeS);
  const float oldY=(int)ground(oldSled)-1, newY=(int)ground(sled)-1;
  for(int x=0;x<W;++x)for(int kind=0;kind<2;++kind) {
    uint32_t &count=onGround[x][kind];
    if(!count)continue;
    const float y=ground(x)-6;
    if(caught(x-oldSled,y-oldY,x-sled,y-newY,direction,pose,kind,6)){
      groundPickups+=count;count=0;
    } else SceneArt::drawGift(out,x,lroundf(y),kind,6,255);
  }
  for(auto &p:gifts) {
    if(p.age==0)continue;
    const float x0=p.x,y0=p.y;
    p.age+=dt;
    const float sway=sinf(3*p.age+p.phase);
    const float drift=sway*(p.sock?8:4)+tilt*19+wind*.18f;
    const float room=drift<0?p.x-p.lo:p.hi-p.x;
    p.x=clamp(p.x+(drift*clamp(room/10,0,1)+.8f*(p.origin-p.x))*dt,p.lo,p.hi);
    p.vy=fminf(p.sock?41.f:57.f,p.vy+22*dt);
    const float floorY=ground(p.x)-6;
    p.y=fminf(floorY,p.y+p.vy*dt);
    const int giftPose=(int)clamp(lroundf((p.angle+sway*(p.sock?.29f:.13f))/.08f)+6,0,12);
    if(caught(x0-oldSled,y0-oldY,p.x-sled,p.y-newY,direction,pose,p.sock,giftPose)) {
      ++airPickups;p.age=0;continue;
    }
    if(p.y>=floorY) {
      const int x=lroundf(p.x),y=lroundf(ground(x)-6);
      if(overlapsGift(x-lroundf(sled),y-lroundf(newY),direction,pose,p.sock,6))++groundPickups;
      else {++onGround[x][p.sock];SceneArt::drawGift(out,x,y,p.sock,6,255);}
      p.age=0;
    } else SceneArt::drawGift(out,lroundf(p.x),lroundf(p.y),p.sock,giftPose,255);
  }
}

// Cache the one-dimensional pixel coverage for the square core and cross arms.
// Subpixel centers preserve the small size change on the 240-pixel panel.
struct SnowShape { float core[7], wide[7], thin[7]; };
SnowShape snowShapes[2][32][4];
float overlap(float center,float width,int pixel) {
  return fmaxf(0,fminf(pixel+1.f,center+width/2)-fmaxf((float)pixel,center-width/2));
}
void buildSnowShapes() {
  for(int local=0;local<2;++local)for(int k=0;k<32;++k)for(int q=0;q<4;++q){
    const float b=(k+.5f)/32, pos=(q+.5f)/4;
    const float size=1.12f*(local ? .68f+.97f*b : .55f+.85f*b);
    const bool arms=b>(local ? .57f : .75f);
    SnowShape &s=snowShapes[local][k][q];
    for(int i=-3;i<=3;++i){
      s.core[i+3]=overlap(pos,size,i);
      s.wide[i+3]=arms ? overlap(pos,3*size,i) : s.core[i+3];
      s.thin[i+3]=arms ? overlap(pos,.66f,i) : 0;
    }
  }
}
void drawFlake(const Flake &f) {
  int x=(int)floorf(f.x),y=(int)floorf(f.y);
  int level=(f.brightness-65)*32/175;
  const auto &shapes=snowShapes[f.local][level];
  const SnowShape &sx=shapes[(int)((f.x-x)*4)&3],&sy=shapes[(int)((f.y-y)*4)&3];
  const uint16_t color=f.local && level>=20 ? rgb(241,251,255) :
                       level>=13 ? rgb(210,233,242) : rgb(147,182,198);
  for(int j=0;j<7;++j){
    int yy=y+j-3;
    if(!sy.wide[j] || (unsigned)yy>=W)continue;
    for(int i=0;i<7;++i){
      int xx=x+i-3;
      if(!sx.wide[i] || (unsigned)xx>=W)continue;
      float coverage=sx.core[i]*sy.core[j]+(sx.wide[i]-sx.core[i])*sy.thin[j]+
                     sx.thin[i]*(sy.wide[j]-sy.core[j]);
      int a=(int)(coverage*32+.5f);
      if(!a)continue;
      uint16_t &d=out[yy*W+xx];
      const int r=((color>>11)*a+(d>>11)*(32-a)+16)>>5;
      const int g=(((color>>5)&63)*a+((d>>5)&63)*(32-a)+16)>>5;
      const int b=((color&31)*a+(d&31)*(32-a)+16)>>5;
      d=(r<<11)|(g<<5)|b;
    }
  }
}
void snow(float dt, float tilt) {
  stormLeft=fmaxf(0,stormLeft-dt);
  float storm=clamp(stormLeft/1.8f,0,1);
  wind=windDirection*storm*(85+25*sinf(timeS*4));
  for (int i = 0; i < active;) {
    Flake &f = flakes[i];
    const float brightness=(f.brightness-65)/175.f;
    float vx=tilt*f.speed*1.8f+9*oscillate((int)(timeS*40.74f)+f.phase)+wind*(.7f+.5f*brightness);
    if(f.flutterRate>0){
      f.pathX+=(f.drift+12*tilt+wind*.18f+
                f.flutterWidth*oscillate((int)(timeS*f.flutterRate*256/Tau)+f.phase))*dt;
      float x=mirrorX(f.pathX);
      vx=dt>0 ? (x-f.x)/dt : 0;
      f.x=x;
    }else{
      f.x+=vx*dt;
      if(f.x<0)f.x+=W;
      if(f.x>=W)f.x-=W;
    }
    f.y += f.speed * dt * sqrtf(1 - .6f * tilt * tilt) + storm*(40+24*brightness)*dt;
    if (f.y >= ground(f.x)) {
      int k = indexAt(f.x);
      bank[k] = fminf(15, bank[k] + .52f);
      if (f.local)
        ++localLandings;
      int column = nextGift();
      if (column >= 0) {
        f = localFlake(column);
      } else if (i >= BaseSnow && storm<=.035f) {
        f = flakes[--active];
        continue;
      } else {
        f = fresh(-rnd() * 4, rnd() * W);
      }
    }
    const int x = (int)floorf(f.x + .5f), y = (int)floorf(f.y + .5f);
    if(storm>.015f) {
      for(int j=1;j<=4;++j)
        light(x-(int)lroundf(vx*j*.01125f*storm),y-(int)lroundf(.825f*j*storm),Ice,(int)(storm*(110-j*18)));
    }
    drawFlake(f);
    ++i;
  }
  // Exchange snow across each edge, with a downhill bias and closed boundaries.
  memcpy(nextBank, bank, sizeof bank);
  for (int x = 0; x < W - 1; ++x) {
    float loose = tilt >= 0 ? bank[x] - 9 : bank[x + 1] - 9;
    float room = tilt >= 0 ? 15 - bank[x + 1] : 15 - bank[x];
    float slide = tilt * fminf(loose, room) * fminf(.48f, dt * 12);
    float flux = (bank[x] - bank[x + 1]) * dt * 1.5f + slide;
    nextBank[x] -= flux;
    nextBank[x + 1] += flux;
  }
  for (int x = 0; x < W; ++x) {
    bank[x] = clamp(nextBank[x] + (restingBank[x] - nextBank[x]) * dt * .08f, 9, 15);
    int top = W - (int)lroundf(bank[x]);
    for (int y = top; y < W; ++y) {
      float depth = (float)(y - top) / (W - 1 - top);
      out[y * W + x] = rgb(188 - 81 * depth, 226 - 68 * depth, 234 - 55 * depth);
    }
    out[top * W + x] = rgb(235, 250, 255);
  }
}
void ride(float dt, float tilt) {
  const float oldSled=sled;
  float sledTilt = clamp(tilt * 3.2f, -1.f, 1.f);
  if (autoGiftSlot >= 0) {
    const Gift &gift = gifts[autoGiftSlot];
    if (gift.age > 0) {
      autoGoalX = clamp(gift.x, 24.f, 216.f);
      autoHoldUntil = timeS + .6f;
    } else if (timeS >= autoHoldUntil) {
      autoGiftSlot = -1;
      autoReturnUntil = timeS + 2.5f;
    }
    if (autoGiftSlot >= 0)
      sledTilt = clamp((autoGoalX - sled) * .075f - velocity * .028f, -1.f, 1.f);
  }
  if (autoGiftSlot < 0 && fabsf(tilt) < .05f && timeS < autoReturnUntil) {
    sledTilt = clamp((120.f - sled) * .045f - velocity * .032f, -1.f, 1.f);
    if (fabsf(120.f - sled) < 2.f && fabsf(velocity) < 3.f) autoReturnUntil = 0;
  }
  velocity = (velocity + sledTilt * 160 * dt) * expf(-1.55f * dt);
  sled += velocity * dt;
  if (sled < 24 || sled > 216) {
    sled = clamp(sled, 24, 216);
    velocity *= -.28f;
  }
  if (fabsf(velocity) > 2)
    direction = velocity > 0 ? 1 : -1;
  panicTime = fabsf(velocity) > 15 ? .32f : fmaxf(0, panicTime - dt);
  const float speed=fabsf(velocity);
  sprayRemainder+=fmaxf(0,speed-5)*1.45f*dt;
  while(sprayRemainder>=1){
    --sprayRemainder;
    const float x=sled-direction*(16+rnd()*3);
    spray[sprayIndex]={x,ground(x)-3-rnd()*2,-velocity*(.26f+.42f*rnd()),
                      -10-speed*.13f-rnd()*22,.78f};
    sprayIndex=(sprayIndex+1)%48;
  }
  for(auto &p:spray){
    if(p.life<=0)continue;
    p.life-=dt;p.vy+=82*dt;p.x+=p.vx*dt;p.y+=p.vy*dt;
    if(p.life<=0 || p.y>=ground(p.x)){p.life=0;continue;}
    const float fade=fminf(1,p.life/.32f);
    // A bright ice grain with a tapered blue-white streak behind its motion.
    for(int k=3;k>=1;--k)
      dot(p.x-p.vx*k*.035f,p.y-p.vy*k*.020f,Ice,(int)(fade*(134-30*k)));
    light(lroundf(p.x),lroundf(p.y),Ice,(int)(255*fade));
  }
  updateGifts(dt,tilt,oldSled);
  SceneArt::drawSanta(out, (int)lroundf(sled), (int)ground(sled) - 1, direction, panicTime > 0,
                      timeS);
}
} // namespace

void setBuffer(uint16_t *pixels) {
  out = pixels;
}
void begin(uint16_t *pixels) {
  out = pixels;
  const int colors[][3] = {{8, 255, 162}, {255, 179, 44}, {215, 238, 255}, {255, 245, 199}};
  for (int i = 0; i < 256; ++i) {
    wave[i] = sinf(i * Tau / 256);
    for (int j = 0; j < 4; ++j)
      palette[j][i] =
          rgb(colors[j][0] * i / 255, colors[j][1] * i / 255, colors[j][2] * i / 255);
  }
  makeGlows();
  buildSnowShapes();
  for (int x = 0; x < W; ++x)
    restingBank[x] = bank[x] = 11.6f + 1.3f * sinf(x * .052f) + .8f * cosf(x * .095f);
  for (int i = 0; i < BaseSnow; ++i)
    flakes[i] = fresh(rnd() * 225, rnd() * W);
}
int snowfallBurst(int centerX) {
  const int added = std::min(BurstSize, MaxSnow - active);
  const int lane = centerX < 87 ? 0 : centerX > 153 ? 2 : 1;
  dropGift(lane);
  const int index=(giftSlot+63)%64;
  Gift &gift=gifts[index];
  for(int i=0;i<added;++i)flakes[active++]=localFlake(index);
  gift.owed=BurstSize-added;
  waitingShowers+=gift.owed;
  nextShower=index;
  // Send Santa after this burst's gift; no tilt or touch needed.
  autoGiftSlot=index;
  autoGoalX=clamp(gift.x,24.f,216.f);
  autoHoldUntil=timeS+.6f;
  autoReturnUntil=0;
  if(added<BurstSize) {
    for(int i=0;i<BaseSnow;++i){
      Flake &f=flakes[i];
      if(!f.local && f.y<65 && fabsf(f.x-gift.x)<=28){
        f.local=true;f.speed+=8+13*rnd();giveDrift(f,f.x);
      }
    }
  }
  return added;
}
void startBlizzard(int sign) {
  stormLeft=5;
  for(int i=0;i<active;++i)flakes[i].flutterRate=0;
  windDirection=sign<0?-1:1;
  while(active<MaxSnow)flakes[active++]=fresh(rnd()*221,rnd()*W);
}
int lastGiftX(){return lroundf(gifts[(giftSlot+63)%64].origin);}
bool droppingStocking() {return lastSock;}
uint32_t caughtInAir(){return airPickups;}
uint32_t caughtOnGround(){return groundPickups;}
int flakeCount() { return active; }
uint32_t landedSnow() { return localLandings; }
void frame(float dt, float tilt) {
  // Wrap on a common period for tree rotation and animation oscillators.
  timeS += dt;
  if (timeS > 5 * Tau * 100)
    timeS -= 5 * Tau * 100;
  cs = cosf(timeS * .4f);
  sn = sinf(timeS * .4f);
  memcpy(out, Art::background, W * W * sizeof(*out));
  tree();
  snow(dt, tilt);
  ride(dt, tilt);
}
} // namespace Scene
