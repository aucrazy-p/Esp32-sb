#pragma once

#include "compact_square.h"
#include "ui/control_layout.h"
#include "ui/control_shape.h"

#ifdef ESP_PLATFORM
#include "board_profiles.h"
#endif

namespace tt::layout {

inline PixelRect scaled(const BoardLayout& canvas, PixelRect position)
{
    return canvas.rect(position.x, position.y, position.w, position.h);
}

enum ToolKey : unsigned { Previous, Next, Case, Space, Delete };

struct KeyboardPositions {
    PixelRect ssid{};
    PixelRect password{};
    PixelRect visibility{};
    Pixels key_origin;
    Pixels key_step;
    PixelRect first_tool{};
    int tool_step;
    PixelRect back{};
    PixelRect connect{};
    PixelRect status{};
    int radius;
};

inline constexpr KeyboardPositions square_keyboard{
    .ssid = {12, 12, 456, 58}, .password = {12, 82, 360, 58}, .visibility = {382, 82, 86, 58},
    .key_origin = {12, 152}, .key_step = {66, 58}, .first_tool = {12, 268, 87, 52}, .tool_step = 92,
    .back = {12, 382, 222, 76}, .connect = {246, 382, 222, 76}, .status = {16, 328, 448, 44},
    .radius = 8,
};

inline constexpr KeyboardPositions round_keyboard{
    .ssid = {88, 61, 290, 48}, .password = {70, 116, 248, 48}, .visibility = {324, 116, 72, 48},
    .key_origin = {68, 171}, .key_step = {48, 49}, .first_tool = {78, 269, 58, 44}, .tool_step = 62,
    .back = {103, 350, 126, 46}, .connect = {238, 350, 126, 46}, .status = {77, 315, 312, 35},
    .radius = 12,
};

inline constexpr KeyboardPositions wide_keyboard{
    .ssid = {12, 10, 224, 36}, .password = {242, 10, 156, 36}, .visibility = {404, 10, 60, 36},
    .key_origin = {12, 51}, .key_step = {65, 37}, .first_tool = {12, 126, 87, 36}, .tool_step = 91,
    .back = {470, 69, 156, 43}, .connect = {470, 119, 156, 43}, .status = {470, 7, 156, 58},
    .radius = 8,
};

struct KeyboardLayout {
    BoardLayout scale;
    const KeyboardPositions& positions;
    bool wide;
    bool round;

    PixelRect name() const { return scaled(scale, positions.ssid); }
    PixelRect password() const { return scaled(scale, positions.password); }
    PixelRect show() const { return scaled(scale, positions.visibility); }
    PixelRect letter(unsigned index) const
    {
        const int column = static_cast<int>(index % 7);
        const int row = static_cast<int>(index / 7);
        return scale.rect(positions.key_origin.x + column * positions.key_step.x,
                          positions.key_origin.y + row * positions.key_step.y,
                          scale.board.ui.keyboard_key_width_px, scale.board.ui.keyboard_key_height_px);
    }
    PixelRect tool(ToolKey index) const
    {
        auto position = positions.first_tool;
        position.x += static_cast<int>(index) * positions.tool_step;
        return scaled(scale, position);
    }
    PixelRect form(bool connect) const { return scaled(scale, connect ? positions.connect : positions.back); }
    PixelRect status() const { return scaled(scale, positions.status); }
    ControlGeometry control(PixelRect area) const { return {{area, positions.radius}, {area, positions.radius}, {}}; }
};

inline KeyboardLayout keyboard(const BoardProfile& board, int w, int h)
{
    const bool wide = board.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    const bool round = board.ui.menu_layout == MENU_LAYOUT_ROUND_SINGLE_CARD;
    return {{board, w, h}, wide ? wide_keyboard : round ? round_keyboard : square_keyboard, wide, round};
}

struct NetworkPositions {
    PixelRect back{};
    PixelRect close{};
    PixelRect title{};
    PixelRect console_title{};
    PixelRect current{};
    PixelRect forget{};
    PixelRect forget_failed{};
    PixelRect retry{};
    PixelRect refresh{};
    PixelRect rescan{};
    PixelRect manual{};
    PixelRect phone{};
    PixelRect list_label{};
    PixelRect list{};
    PixelRect console_link{};
    PixelRect console_toggle{};
    PixelRect console_address{};
    PixelRect console_devices{};
    PixelRect console_clear{};
    PixelRect modal{};
    int rows;
    int modal_button_height;
    int modal_button_padding;
    int console_label_width;
    int modal_host_offset;
    int row_pitch{};
    int row_gap = 4;
};

inline constexpr NetworkPositions square_network{
    .back = {12, 12, 146, 76}, .close = {380, 12, 88, 76},
    .title = {158, 12, 222, 76}, .console_title = {158, 12, 222, 76},
    .current = {12, 100, 456, 98}, .forget = {372, 126, 80, 39}, .forget_failed = {372, 151, 80, 39},
    .retry = {372, 107, 80, 39}, .refresh = {382, 202, 86, 36}, .rescan = {150, 334, 180, 44},
    .manual = {12, 420, 222, 48}, .phone = {246, 420, 222, 48},
    .list_label = {24, 202, 354, 36}, .list = {12, 245, 456, 165}, .console_link = {12, 202, 456, 46},
    .console_toggle = {370, 100, 98, 84}, .console_address = {12, 194, 456, 124},
    .console_devices = {12, 329, 456, 56}, .console_clear = {12, 397, 456, 70},
    .modal = {32, 90, 416, 300}, .rows = 3, .modal_button_height = 49, .modal_button_padding = 18,
    .console_label_width = 346, .modal_host_offset = 98,
};

inline constexpr NetworkPositions square_network_with_console = [] {
    auto positions = square_network;
    positions.refresh.y = 252;
    positions.rescan = {150, 367, 180, 40};
    positions.list_label.y = 252;
    positions.list = {12, 295, 456, 115};
    positions.rows = 2;
    return positions;
}();

inline constexpr NetworkPositions round_network{
    .back = {154, 22, 158, 42},
    .current = {70, 72, 326, 66}, .forget = {311, 90, 77, 30}, .forget_failed = {311, 106, 77, 30},
    .retry = {311, 74, 77, 30}, .refresh = {100, 369, 84, 48}, .rescan = {145, 286, 176, 42},
    .manual = {191, 369, 84, 48}, .phone = {282, 369, 84, 48},
    .list_label = {81, 139, 304, 26}, .list = {52, 165, 362, 194}, .console_link = {78, 125, 232, 29},
    .console_toggle = {308, 84, 85, 62}, .console_address = {65, 155, 336, 105},
    .console_devices = {68, 269, 330, 54}, .console_clear = {105, 335, 256, 56},
    .modal = {80, 113, 306, 240}, .rows = 4, .modal_button_height = 49, .modal_button_padding = 18,
    .console_label_width = 224, .modal_host_offset = 77,
};

inline constexpr NetworkPositions round_network_with_console = [] {
    auto positions = round_network;
    positions.current.h = 85;
    positions.list_label.y = 157;
    positions.list = {52, 184, 362, 175};
    return positions;
}();

inline constexpr NetworkPositions wide_network{
    .back = {8, 6, 96, 40}, .title = {116, 6, 92, 40}, .console_title = {116, 6, 210, 40},
    .current = {8, 54, 200, 64}, .forget = {144, 81, 61, 29}, .forget_failed = {144, 87, 61, 29},
    .retry = {144, 57, 61, 29}, .refresh = {553, 6, 79, 40}, .rescan = {326, 123, 184, 34},
    .manual = {8, 124, 96, 42}, .phone = {112, 124, 96, 42},
    .list_label = {220, 6, 327, 40}, .list = {220, 54, 412, 112}, .console_link = {13, 94, 128, 22},
    .console_toggle = {158, 54, 91, 53}, .console_address = {259, 54, 373, 63},
    .console_devices = {8, 114, 241, 52}, .console_clear = {259, 124, 373, 42},
    .modal = {91, 9, 458, 154}, .rows = 3, .modal_button_height = 36, .modal_button_padding = 12,
    .console_label_width = 142, .modal_host_offset = 62,
};

inline constexpr NetworkPositions compact_network{
    .back = {8, 4, 64, 54}, .close = {168, 4, 64, 54},
    .title = {74, 4, 92, 54}, .console_title = {74, 4, 92, 54},
    .current = {8, 58, 224, 38}, .forget = {8, 192, 108, 44},
    .forget_failed = {8, 192, 108, 44}, .retry = {168, 59, 64, 36},
    .refresh = {8, 175, 80, 61}, .rescan = {8, 175, 80, 61},
    .manual = {8, 144, 224, 44}, .phone = {96, 175, 136, 61},
    .list_label = {8, 67, 224, 30}, .list = {8, 64, 224, 105}, .console_link = {124, 192, 108, 44},
    .console_toggle = {8, 116, 224, 53}, .console_address = {8, 66, 224, 48},
    .console_clear = compact_square::bottom, .modal = {10, 69, 220, 100},
    .rows = 2, .modal_button_height = 61, .modal_button_padding = 0,
    .console_label_width = 0, .modal_host_offset = 0, .row_pitch = 54, .row_gap = 3,
};

struct NetworkLayout {
    BoardLayout scale;
    const NetworkPositions& positions;
    bool wide;
    bool round;
    bool console_entry;

    bool compact() const
    {
#ifdef ESP_PLATFORM
        return active_board_profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE;
#else
        return &positions == &compact_network;
#endif
    }
    PixelRect back() const { return scaled(scale, positions.back); }
    PixelRect close() const { return scaled(scale, positions.close); }
    PixelRect title(bool console) const { return scaled(scale, console ? positions.console_title : positions.title); }
    PixelRect current() const { return scaled(scale, positions.current); }
    PixelRect forget(bool failed) const { return scaled(scale, failed ? positions.forget_failed : positions.forget); }
    PixelRect retry() const { return scaled(scale, positions.retry); }
    PixelRect cancel() const { return compact() ? scaled(scale, compact_square::bottom) : forget(false); }
    PixelRect refresh(bool empty) const { return scaled(scale, empty ? positions.rescan : positions.refresh); }
    PixelRect manual() const { return scaled(scale, positions.manual); }
    PixelRect compact_setup(bool saved) const
    {
        return saved ? scale.rect(8, 96, 224, 44) : scale.rect(8, 110, 224, 61);
    }
    PixelRect open_networks(bool saved) const
    {
        return saved ? manual() : scaled(scale, compact_square::bottom);
    }
    PixelRect phone(bool keyboard_available) const
    {
        const auto button = scaled(scale, positions.phone);
        if (keyboard_available || compact()) {
            return button;
        }
        const int left = manual().x;
        return {left, button.y, button.x + button.w - left, button.h};
    }

    PixelRect list_label() const { return scaled(scale, positions.list_label); }
    PixelRect list() const { return scaled(scale, positions.list); }
    int row_step() const
    {
        return positions.row_pitch ? scale.rect(0, 0, 1, positions.row_pitch).h : list().h / positions.rows;
    }
    int rows() const { return list().h / std::max(1, row_step()); }
    int max_scroll(size_t count) const
    {
        return std::max(0, static_cast<int>(count) * row_step() - positions.row_gap - list().h);
    }
    PixelRect row(int index, int scroll = 0) const
    {
        auto area = list();
        area.y += index * row_step() - scroll;
        area.h = row_step() - positions.row_gap;
        return area;
    }

    PixelRect console_link() const { return scaled(scale, positions.console_link); }
    PixelRect console_toggle() const { return scaled(scale, positions.console_toggle); }
    PixelRect console_label() const
    {
        const auto toggle = console_toggle();
        const int width = scale.rect(0, 0, positions.console_label_width, 1).w;
        return {toggle.x - width - 6, toggle.y, width, toggle.h};
    }
    PixelRect console_address() const { return scaled(scale, positions.console_address); }
    PixelRect console_devices() const { return scaled(scale, positions.console_devices); }
    PixelRect console_clear() const { return scaled(scale, positions.console_clear); }
    PixelRect modal() const { return scaled(scale, positions.modal); }
    PixelRect modal_button(unsigned index, bool single = false) const
    {
        if (compact()) {
            return scaled(scale, single ? compact_square::bottom
                                        : index == 0 ? compact_square::left_bottom : compact_square::right_bottom);
        }
        const auto area = modal();
        const int padding = positions.modal_button_padding;
        const int height = positions.modal_button_height;
        const int inner = area.w - 2 * padding;
        const int width = single ? inner : (inner - 12) / 2;
        return {area.x + padding + static_cast<int>(index) * (width + 12),
                area.y + area.h - padding - height, width, height};
    }

    int panel_radius() const { return round ? 12 : 8; }
    ControlGeometry button(PixelRect area) const
    {
        return {{area, round ? area.h / 2 : panel_radius()}, {area, 8}, {}};
    }
    ControlGeometry panel_control(PixelRect area) const { return {{area, panel_radius()}, {area, 8}, {}}; }
    ControlGeometry list_control(PixelRect area) const { return {{area, panel_radius()}, {area, 8}, list()}; }
};

inline NetworkLayout network_layout(const BoardProfile& board, int w, int h, bool console_entry)
{
#ifdef ESP_PLATFORM
    constexpr auto family = active_board_profile.ui.menu_layout;
#else
    const auto family = board.ui.menu_layout;
#endif
    if (family == MENU_LAYOUT_COMPACT_SQUARE) {
        return {{board, w, h}, compact_network, false, false, console_entry};
    }
    if (family == MENU_LAYOUT_WIDE_4COL) {
        return {{board, w, h}, wide_network, true, false, console_entry};
    }
    if (family == MENU_LAYOUT_ROUND_SINGLE_CARD) {
        return {{board, w, h}, console_entry ? round_network_with_console : round_network, false, true, console_entry};
    }
    return {{board, w, h}, console_entry ? square_network_with_console : square_network, false, false, console_entry};
}

}
