#pragma once

#include <cstdint>

namespace tt {

struct SimBoardInfo {
    const char* slug;
    const char* model_name;
    const char* display_name;
    const char* vendor;
    int32_t width;
    int32_t height;
    int32_t shape;
    int32_t layout;
    float width_mm;
    float height_mm;
    int32_t capacity_halves;
    int32_t battery_supported;
};

struct SimControlShape {
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int32_t radius;
};

struct SimControl {
    char id[96];
    char label[128];
    SimControlShape draw;
    SimControlShape hit;
    SimControlShape clip;
    int32_t clipped;
    int32_t visible;
    int32_t enabled;
    int32_t landmark;
};

}

extern "C" {

int sim_board_count();
bool sim_board_info(int index, tt::SimBoardInfo* out);
int sim_controls(tt::SimControl* controls, int capacity, bool measure_text);

}
