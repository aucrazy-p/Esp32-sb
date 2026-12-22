#pragma once
#include <stdint.h>
inline void musicBadge(uint16_t *frame,unsigned count,bool show,bool paused) {
  if(!show && !count)return;
  for(int y=-11;y<=11;++y)for(int x=-11;x<=11;++x){
    int r=x*x+y*y;
    if(r>121)continue;
    bool mark=false;
    if(show) {
      int ax=x<0?-x:x,ay=y<0?-y:y;
      mark=paused?(ax>=2 && ax<=4 && ay<=5):(x>=-3 && x<=6 && ay*2<=6-x);
    }else{
      for(unsigned i=0;i<count;++i){
        int dx=x-(int(i)*6-int(count-1)*3);
        if(dx*dx+y*y<=4)mark=true;
      }
    }
    frame[(y+17)*240+x+222]=mark?0xffb8:r>=105?0x5e79:0x08e5;
  }
}

// Five lit segments above the star. The active direction lights up in gold.
inline void volumeBadge(uint16_t *frame,unsigned level,int direction) {
  for(int y=-7;y<=7;++y)for(int x=-48;x<=48;++x){
    int ax=x<0?-x:x, ay=y<0?-y:y;
    int dx=ax>41?ax-41:0;
    if(dx*dx+y*y>49)continue;
    uint16_t ink=dx*dx+y*y>=40?0x3492:0x08c5;
    if(ax<=31 && ay<=3){
      unsigned k=(x+31)/13;
      int offset=(x+31)%13;
      if(offset<11 && !(ay==3 && (offset==0 || offset==10))){
        bool lit=k<level;
        ink=lit?(ay==3?0x34f3:ay==2?0x47f9:0xaffd):0x19c9;
        if(lit && k+1==level && ay<3)ink=0xff39;
      }
    }
    if((ay==0 && ax>=36 && ax<=44) || (x==40 && ay<=4))
      ink=direction*x>0?0xff23:0xffff;
    frame[(10+y)*240+120+x]=ink;
  }
}
