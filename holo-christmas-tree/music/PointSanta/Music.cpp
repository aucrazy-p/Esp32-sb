#include <Arduino.h>
#include <driver/i2s.h>
#include <atomic>
#include "Music.h"
#include "Player.h"
#include "Volume.h"

namespace Music {
static std::atomic<bool> hold(false);
static std::atomic<unsigned> elapsed(0), level(VolumeMode::initial);
void setLevel(unsigned value){level.store(VolumeMode::sanitize(value));}
bool paused(){return hold.load();}
bool toggle(){bool p=!paused(); hold.store(p);return p;}
unsigned positionMs(){return elapsed.load();}
static void stream(void*) {
  MusicStream song;
  VolumeGain gain(level.load());
  int32_t data[128*2];
  unsigned tone=0, cycles=0;
  for(;;){
    bool muted=paused();
    const unsigned volume=level.load();
    for(unsigned i=0;i<128;++i){
      int v;
      if(tone<16800){
        const int edge=min(576,min(int(tone),16799-int(tone)));
        v=int(4096.f*sinf(tone*.1151917353f)*edge/576.f);
        ++tone;
      }else v=song.next(muted);
      v=gain.apply(v,volume);
      data[i*2]=data[i*2+1]=int32_t(v)*65536;
    }
    size_t sent=0;
    while(sent<sizeof data){
      size_t n=0;
      esp_err_t e=i2s_write(I2S_NUM_0,(uint8_t*)data+sent,sizeof(data)-sent,&n,pdMS_TO_TICKS(100));
      sent+=n;
      if(e!=ESP_OK || !n){
        Serial.printf("I2S error %d\n",int(e));delay(50);
      }
    }
    elapsed.store(song.position/48);
    if(cycles!=song.loops){cycles=song.loops;Serial.printf("music loop %u\n",cycles);}
  }
}
bool begin(){
  i2s_config_t cfg={};
  cfg.mode=i2s_mode_t(I2S_MODE_MASTER|I2S_MODE_TX);
  cfg.sample_rate=48000;
  cfg.bits_per_sample=I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format=I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count=6;
  cfg.dma_buf_len=128;
  cfg.tx_desc_auto_clear=true;
  i2s_pin_config_t pins={};
  pins.mck_io_num=I2S_PIN_NO_CHANGE;
  pins.bck_io_num=1;
  pins.ws_io_num=2;
  pins.data_out_num=4;
  pins.data_in_num=I2S_PIN_NO_CHANGE;
  if(i2s_driver_install(I2S_NUM_0,&cfg,0,nullptr)!=ESP_OK)return false;
  if(i2s_set_pin(I2S_NUM_0,&pins)==ESP_OK &&
     xTaskCreatePinnedToCore(stream,"Music",4096,nullptr,2,nullptr,0)==pdPASS)return true;
  i2s_driver_uninstall(I2S_NUM_0);
  return false;
}
}
