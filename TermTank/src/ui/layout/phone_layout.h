#pragma once

#include <array>

#include "sys/provisioning.h"
#include "compact_square.h"
#include "ui/control_layout.h"
#include "ui/control_shape.h"

namespace tt::layout {

struct PhoneResultPositions {
    PixelRect card{};
    PixelRect heading{};
    PixelRect target{};
    PixelRect console{};
    PixelRect address{};
    PixelRect ip{};
    PixelRect switch_network{};
    std::array<PixelRect, 3> steps{};
    PixelRect progress{};
    PixelRect password{};
    PixelRect countdown{};
};

struct PhoneTimeoutPositions {
    PixelRect icon{};
    PixelRect heading{};
    PixelRect reason{};
    PixelRect hint{};
};

struct PhonePositions {
    PixelRect back{};
    PixelRect result_back{};
    PixelRect close{};
    PixelRect action{};
    PixelRect result_action{};
    PixelRect restart{};
    PixelRect title{};
    PixelRect result_title{};
    PixelRect card{};
    PixelRect opening{};
    Pixels qr_origin{};
    PixelRect hotspot{};
    PixelRect secret{};
    PixelRect step{};
    int step_pitch{};
    PixelRect step_label{};
    PixelRect step_detail{};
    PixelRect countdown{};
    PixelRect failed_target{};
    PixelRect failed_countdown{};
    PixelRect band_hint{};
    PhoneResultPositions result{};
    PhoneTimeoutPositions timeout{};
    int back_radius = 8;
    int close_radius = 8;
    int action_radius = 8;
    int restart_radius = 8;
};

inline constexpr PhonePositions square_phone{
    .back = {12, 12, 146, 76}, .result_back = {12, 12, 146, 76}, .close = {380, 12, 88, 76},
    .action = {12, 412, 456, 56}, .result_action = {12, 412, 456, 56}, .restart = {120, 318, 240, 56},
    .title = {158, 12, 222, 76}, .result_title = {158, 12, 222, 76}, .card = {12, 100, 456, 300},
    .opening = {16, 150, 448, 132}, .qr_origin = {24, 107}, .hotspot = {27, 288, 170, 31},
    .secret = {24, 318, 176, 32}, .step = {214, 115, 30, 30}, .step_pitch = 75,
    .step_label = {255, 115, 196, 30}, .step_detail = {255, 147, 197, 28},
    .countdown = {28, 352, 426, 38}, .failed_target = {24, 352, 250, 38},
    .failed_countdown = {252, 352, 197, 38},
    .result = {
        .card = {12, 100, 456, 300}, .heading = {24, 117, 432, 35}, .target = {39, 156, 402, 36},
        .console = {0, 196, 480, 30}, .address = {0, 230, 480, 50},
        .ip = {0, 280, 480, 32}, .switch_network = {0, 311, 480, 30},
        .steps = {{{0, 204, 480, 35}, {0, 242, 480, 35}, {0, 280, 480, 35}}},
        .progress = {36, 324, 408, 7}, .password = {0, 377, 480, 24}, .countdown = {22, 344, 436, 32},
    },
    .timeout = {{0, 129, 480, 57}, {0, 189, 480, 44}, {0, 234, 480, 34}, {0, 267, 480, 31}},
};

inline constexpr PhonePositions round_phone{
    .back = {153, 22, 160, 42}, .result_back = {153, 22, 160, 42}, .close = {324, 49, 40, 36},
    .action = {113, 388, 240, 46}, .result_action = {133, 372, 200, 50}, .restart = {122, 300, 222, 46},
    .opening = {16, 150, 434, 132}, .qr_origin = {145, 67}, .hotspot = {108, 239, 250, 33},
    .secret = {104, 271, 258, 32}, .step = {47, 306, 120, 32}, .step_pitch = 126,
    .countdown = {48, 347, 370, 34}, .band_hint = {85, 373, 296, 16},
    .result = {
        .card = {63, 145, 340, 187}, .heading = {24, 87, 418, 35}, .target = {39, 115, 388, 36},
        .console = {0, 154, 466, 30}, .address = {0, 187, 466, 50},
        .ip = {0, 238, 466, 32}, .switch_network = {0, 264, 466, 30},
        .steps = {{{0, 151, 466, 35}, {0, 189, 466, 35}, {0, 227, 466, 35}}},
        .progress = {105, 271, 256, 7}, .password = {0, 337, 466, 24}, .countdown = {86, 294, 294, 32},
    },
    .timeout = {{0, 129, 466, 57}, {0, 189, 466, 44}, {0, 234, 466, 34}, {0, 267, 466, 31}},
    .back_radius = 20, .close_radius = 16, .action_radius = 22, .restart_radius = 21,
};

inline constexpr PhonePositions wide_phone{
    .back = {176, 8, 84, 38}, .result_back = {472, 48, 84, 38}, .close = {592, 8, 40, 38},
    .action = {446, 132, 186, 32}, .result_action = {472, 96, 160, 68}, .restart = {404, 67, 196, 49},
    .title = {276, 8, 220, 38}, .result_title = {472, 8, 116, 38},
    .opening = {16, 65, 520, 53}, .qr_origin = {6, 0}, .hotspot = {176, 48, 163, 40},
    .secret = {325, 49, 148, 37}, .step = {176, 91, 147, 32}, .step_pitch = 154,
    .countdown = {176, 132, 255, 32}, .band_hint = {482, 49, 149, 36},
    .result = {
        .heading = {16, 7, 126, 35}, .target = {144, 7, 312, 35}, .address = {16, 45, 448, 45},
        .ip = {16, 92, 430, 30}, .steps = {{{16, 51, 455, 34}}},
        .progress = {16, 103, 422, 6}, .password = {200, 130, 244, 34}, .countdown = {16, 130, 416, 34},
    },
    .timeout = {.heading = {22, 50, 350, 33}, .reason = {22, 86, 372, 27}, .hint = {22, 116, 390, 28}},
};

struct StandalonePhoneLayout {
    int w;
    int h;

    PixelRect area(PixelRect position) const
    {
        const int left = position.x * w / 240;
        const int top = position.y * h / 240;
        return {left, top, (position.x + position.w) * w / 240 - left,
                (position.y + position.h) * h / 240 - top};
    }

    PixelRect qr_area(int modules) const
    {
        return area(modules == 25 ? PixelRect{37, 6, 165, 165} : PixelRect{46, 15, 148, 148});
    }

    ControlGeometry back(bool code) const
    {
        return button(code ? compact_square::left_bottom : compact_square::back);
    }

    ControlGeometry close() const { return button(compact_square::close); }
    ControlGeometry details() const { return button(compact_square::right_bottom); }
    ControlGeometry show_code() const { return button(compact_square::left_bottom); }
    ControlGeometry finish() const { return button(compact_square::right_bottom); }
    ControlGeometry action() const { return button(compact_square::bottom); }
    PixelRect title() const { return area(compact_square::title); }
    PixelRect content() const { return area({8, 68, 224, 100}); }
    PixelRect details_text() const { return area({14, 67, 212, 104}); }

private:
    ControlGeometry button(PixelRect position) const
    {
        const auto area_on_screen = area(position);
        return {{area_on_screen, 8}, {area_on_screen, 8}, {}};
    }
};

struct PhoneLayout {
    BoardLayout scale;
    const PhonePositions& positions;
    bool wide;
    bool round;

    PixelRect area(PixelRect position) const
    {
        return scale.rect(position.x, position.y, position.w, position.h);
    }

    static bool showing_result(ProvisionState state)
    {
        return state == ProvisionState::Connecting || state == ProvisionState::Connected;
    }

    ControlGeometry back(ProvisionState state) const
    {
        return button(showing_result(state) ? positions.result_back : positions.back, positions.back_radius);
    }

    ControlGeometry close() const { return button(positions.close, positions.close_radius); }

    ControlGeometry action(ProvisionState state) const
    {
        return button(showing_result(state) ? positions.result_action : positions.action, positions.action_radius);
    }

    ControlGeometry restart() const { return button(positions.restart, positions.restart_radius); }

    PixelRect qr() const
    {
        return scale.rect(positions.qr_origin.x, positions.qr_origin.y,
                          scale.board.ui.qr_width_px, scale.board.ui.qr_height_px);
    }

    PixelRect step(unsigned index) const
    {
        auto position = positions.step;
        if (wide || round) {
            position.x += static_cast<int>(index) * positions.step_pitch;
        } else {
            position.y += static_cast<int>(index) * positions.step_pitch;
        }
        return area(position);
    }

    PixelRect step_text(PixelRect position, unsigned index) const
    {
        position.y += static_cast<int>(index) * positions.step_pitch;
        return area(position);
    }

private:
    ControlGeometry button(PixelRect position, int radius) const
    {
        const auto box = area(position);
        return {{box, radius}, {box, 0}, {}};
    }
};

inline PhoneLayout phone(const BoardProfile& board, int w, int h)
{
    const bool wide = board.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool round = board.ui.menu_layout == MENU_LAYOUT_ROUND_SINGLE_CARD;
    return {{board, w, h}, wide ? wide_phone : round ? round_phone : square_phone, wide, round};
}

}
