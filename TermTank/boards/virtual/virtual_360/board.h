#pragma once

#include "board_description.h"

namespace tt::boards::virtual_360 {

inline constexpr BoardHardware hardware{
    .vendor = "Virtual",
    .model_name = "Virtual Square 360",
    .display_name = "Square-360",
    .firmware_slug = "virtual_360",
    .native_width = 360,
    .native_height = 360,
    .width_mm = 45.f,
    .height_mm = 45.f,
    .touch_points = 1,
};

inline constexpr BoardProfile profile = [] {
    BoardProfile board{.hardware = hardware};
    board.ui.ref_width = 480;
    board.ui.ref_height = 480;
    board.ui.menu_hot_width_px = 174;
    board.ui.menu_hot_height_px = 48;
    return board;
}();

}
