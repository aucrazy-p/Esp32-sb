#pragma once

// Ported from superhq221/holo-christmas-tree music/PointSanta/Player.h.
// IMA ADPCM decoding of the 24 kHz mono "Fairy Christmas" track, linearly
// interpolated to 48 kHz output frames (framesPerSample = 2).

#include <cstdint>

#include "Track.h"

namespace tt::holo {

class MusicStream {
    int predictor = 0, index = 0, previous = 0, target = 0;
    unsigned phase = 0, block = 0, sample = 0;
    int gain = 240;

    int decode()
    {
        static const int change[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
        static const int stepSize[89] = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
            73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
            449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
            2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
            7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
            24623, 27086, 29794, 32767};
        const uint8_t* p = recording_start + block;
        if (!sample) {
            predictor = static_cast<int16_t>(p[0] | (p[1] << 8));
            index = p[2] < 89 ? p[2] : 88;
        } else {
            const unsigned n = sample - 1;
            const int code = (p[4 + n / 2] >> (4 * (n & 1))) & 15;
            const int s = stepSize[index], d = s >> 3;
            int step = d;
            if (code & 1) step += s >> 2;
            if (code & 2) step += s >> 1;
            if (code & 4) step += s;
            predictor += (code & 8) ? -step : step;
            if (predictor > 32767) predictor = 32767;
            if (predictor < -32768) predictor = -32768;
            index += change[code & 7];
            if (index < 0) index = 0;
            if (index > 88) index = 88;
        }
        if (++sample == 505) {
            sample = 0;
            block += 256;
            if (block == trackBytes) block = 0;
        }
        return predictor;
    }

public:
    uint32_t position = 0;
    uint32_t loops = 0;

    // 5 ms ramp avoids clicks when pausing/resuming. At zero gain the decoder stops advancing.
    int next(bool pause)
    {
        if (pause && gain == 0) return 0;
        if (pause) --gain;
        else if (gain < 240) ++gain;
        if (!phase) {
            const int v = decode();
            int a = (v < 0 ? -v : v) / 4;
            if (a > 1900) a = 1900 + (a - 1900) / 4;
            target = v < 0 ? -a : a;
        }
        const int out = previous + (target - previous) * static_cast<int>(++phase) / static_cast<int>(framesPerSample);
        if (phase == framesPerSample) {
            phase = 0;
            previous = target;
        }
        // Skip zero padding in the last IMA block.
        if (++position == trackFrames) {
            position = block = sample = phase = 0;
            previous = 0;
            ++loops;
        }
        return out * gain / 240;
    }
};

}  // namespace tt::holo
