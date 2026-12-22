#pragma once
namespace Music {
  bool begin();
  void setLevel(unsigned value);
  bool toggle();
  bool paused();
  unsigned positionMs();
}
