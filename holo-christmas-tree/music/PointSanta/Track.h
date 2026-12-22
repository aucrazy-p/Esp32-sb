#pragma once
#include <stdint.h>
constexpr unsigned trackBytes = 2528 * 256;
constexpr unsigned trackSamples = 1276416;
constexpr unsigned framesPerSample = 2;
constexpr unsigned trackFrames = trackSamples * framesPerSample;
static_assert((trackSamples+504)/505*256==trackBytes, "invalid block count");
extern const uint8_t recording[trackBytes];
