#pragma once
#include <stdint.h>
constexpr unsigned trackBytes = 2528 * 256;
constexpr unsigned trackSamples = 1276416;
constexpr unsigned framesPerSample = 2;
constexpr unsigned trackFrames = trackSamples * framesPerSample;
static_assert((trackSamples+504)/505*256==trackBytes, "invalid block count");
// "Fairy Christmas" embedded as a binary blob via target_add_binary_data.
extern const uint8_t recording_start[] asm("_binary_Track_bin_start");
