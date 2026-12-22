#pragma once
#include "Motion.h"
#include "Shake.h"
#include "Volume.h"

// This mounting uses the same 180 degree orientation as the first audio build.
// Rotate in-plane acceleration and roll with the display. Z stays normal to it.
constexpr int panelRotation=2;
constexpr int axisSign=(panelRotation==2)?-1:1;
struct Gesture { TapEvent tap; int shake; bool toggle; };
class Controls {
  Shake shaker;
  TapEvent pending[2];
  uint32_t last=0;

  static constexpr unsigned gap=330;
public:
  Motion motion;
  VolumeMode volume;
  unsigned count=0;
  template<typename Emit>
  void sample(float x,float y,float z,float gyroY,uint32_t now,Emit emit) {
    x*=axisSign;
    y*=axisSign;
    gyroY*=axisSign;
    const int gust=shaker.sample(x,y,z,now);
    bool tap=motion.sample(x,y,z,now,gyroY);
    if(volume.active){
      volume.update(motion.tilt,now);
      if(!volume.active)shaker=Shake{};
      return;
    }
    if(gust || shaker.inSwing(now)){
      count=0;
      if(gust)emit(Gesture{{},gust,false});
      return;
    }
    // Wait one inter-tap interval before interpreting the third tap.
    if(count && now-last>gap){
      if(count==3)emit(Gesture{{},0,true});
      else for(unsigned i=0;i<count;++i)emit(Gesture{pending[i],0,false});
      count=0;
    }
    if(!tap)return;
    last=now;
    if(count<2)pending[count]=motion.tap;
    if(++count==4){
      count=0;
      volume.enter(now);
    }
  }
};
