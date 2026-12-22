#pragma once
#include <stdint.h>
struct VolumeMode {
  static constexpr unsigned initial=4;
  static unsigned sanitize(unsigned n) {return n>=1 && n<=5?n:initial;}
  unsigned level=initial;
  bool active=false;
  int direction=0;
private:
  uint32_t entered=0, lastLean=0, since=0;
  bool moved=false, repeat=false;
public:
  void enter(uint32_t now){
    entered=lastLean=since=now;
    active=true;
    moved=repeat=false;
    direction=0;
  }
  void update(float tilt,uint32_t now){
    if(!active)return;
    if(now-entered<300)return; // Let the fourth knock settle.
    int d=tilt>.14f?1:tilt<-.14f?-1:0;
    if(direction && tilt*direction>.085f)d=direction;
    if(d!=direction){direction=d;since=now;repeat=false;}
    if(d){
      lastLean=now;
      if(now-since>=(repeat?550u:180u)){
        if(d>0 && level<5)++level;
        if(d<0 && level>1)--level;
        since=now;
        repeat=moved=true;
      }
    }
    if(now-entered>=15000 || now-lastLean>=(moved?2000u:5000u)){
      active=false;direction=0;
    }
  }
};
// A 20 ms fade per step smooths transitions. Full scale equals the previous build.
class VolumeGain {
  int gain;
public:
  explicit VolumeGain(unsigned level):gain(960*int(VolumeMode::sanitize(level))){}
  int apply(int sample,unsigned level){
    const int goal=960*int(level);
    gain+=(gain<goal)-(gain>goal);
    return sample*gain/4800;
  }
};
