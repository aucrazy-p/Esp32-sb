#pragma once
#include <math.h>
#include <stdlib.h>
#include <stdint.h>

// QMI8658 data is in g. Remove gravity and damp very short impact spikes
// before counting sustained strokes of alternating sign along the same axis.
class Shake {
  float gravity[3]={}, motion[3]={};
  uint32_t previous=0, onset=0, lastStroke=0, lastSwing=0, lastStorm=0;
  int candidate=0, lastDirection=0, strokes=0;
  bool ready=false, swung=false, triggered=false;
public:
  bool inSwing(uint32_t now) const { return swung && now-lastSwing<160; }
  int sample(float x,float y,float z,uint32_t now) {
    const uint32_t dt=now-previous;
    previous=now;
    const float a[3]={x,y,z};
    if(!ready || dt>100) {
      for(int i=0;i<3;++i){ gravity[i]=a[i]; motion[i]=0; }
      ready=true;swung=false;candidate=lastDirection=strokes=0;return 0;
    }
    int axis=0;
    for(int i=0;i<3;++i) {
      gravity[i]+=(a[i]-gravity[i])*dt/(320.f+dt);
      motion[i]+=(a[i]-gravity[i]-motion[i])*dt/(15.f+dt);
      if(fabsf(motion[i])>fabsf(motion[axis]))axis=i;
    }
    if(fabsf(motion[axis])<.48f) {candidate=0;return 0;}
    const int direction=(axis+1)*(motion[axis]>0?1:-1);
    if(candidate!=direction){candidate=direction;onset=now;return 0;}
    if(now-onset<22)return 0;
    swung=true;lastSwing=now;
    if(triggered && now-lastStorm<1100)return 0;
    if(now-lastStroke>500 || abs(lastDirection)!=abs(direction))strokes=0;
    if(strokes && (lastDirection==direction || now-lastStroke<45))return 0;
    lastDirection=direction;lastStroke=now;
    if(++strokes<3)return 0;
    strokes=0;triggered=true;lastStorm=now;
    return direction>0?1:-1;
  }
};
