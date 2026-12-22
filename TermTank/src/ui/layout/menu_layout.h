#pragma once

#include <array>

#include "ui/control_layout.h"

#ifdef ESP_PLATFORM
#include "board_profiles.h"
#endif

namespace tt {

struct MenuGeometry {
    struct Header {
        PixelRect band{};
        PixelRect title{};
        PixelRect back{};
        PixelRect close{};
        PixelRect system_network{};
        PixelRect network_signal{};
        PixelRect network_title{};
        PixelRect network_caption{};
        PixelRect system_close{};
        PixelRect navigation{};
        PixelRect short_telemetry{};
        PixelRect sonar{};
        PixelRect telemetry{};
        std::array<PixelRect, 3> tabs{};
        PixelRect notice{};
    } header{};

    struct Biology {
        PixelRect actions{};
        PixelRect release{};
        PixelRect add{};
        PixelRect count{};
        PixelRect detail{};
        PixelRect specimen{};
        PixelRect name{};
        PixelRect caption{};
        PixelRect card{};
        PixelRect reticle{};
        PixelRect detail_link{};
        PixelRect points{};
        PixelRect capacity{};
        PixelRect locked_specimen{};
        PixelRect locked_lore{};
        PixelRect hidden_lore{};
        std::array<PixelRect, 2> wings{};
    } biology{};

    struct Filmstrip {
        PixelRect rail{};
        PixelRect rail_arrow{};
        PixelRect page_index{};
        std::array<PixelRect, 3> slots{};
        std::array<PixelRect, 3> art{};
        std::array<PixelRect, 3> names{};
        std::array<PixelRect, 3> badges{};
    } filmstrip{};

    struct Archive {
        PixelRect main_card{};
        PixelRect specimen{};
        PixelRect title{};
        PixelRect lore{};
        PixelRect empty_card{};
        PixelRect empty_label{};
        PixelRect profile_head{};
        PixelRect profile_name{};
        std::array<PixelRect, 3> readouts{};
        std::array<PixelRect, 3> short_readouts{};
        PixelRect previous{};
        PixelRect next{};
        PixelRect index{};
    } archive{};

    struct Scape {
        PixelRect panel{};
        PixelRect weed_label{};
        PixelRect weed_meter{};
        PixelRect weed_count{};
        std::array<PixelRect, 3> actions{};
        std::array<PixelRect, 4> themes{};
    } scape{};

    struct System {
        std::array<PixelRect, 4> cards{};
        std::array<PixelRect, 4> labels{};
        std::array<PixelRect, 4> values{};
        std::array<PixelRect, 2> enable{};
        std::array<PixelRect, 2> open{};
        std::array<PixelRect, 3> leds{};
        std::array<PixelRect, 3> segments{};
        std::array<PixelRect, 4> brightness{};
        PixelRect sonar{};
        PixelRect narrow_network{};
        PixelRect network{};
        PixelRect brightness_card{};
        PixelRect brightness_label{};
        PixelRect brightness_value{};
    } system{};

    struct Clock {
        PixelRect enabled{};
        PixelRect hour_up{};
        PixelRect hour_down{};
        PixelRect minute_up{};
        PixelRect minute_down{};
        PixelRect digits{};
        PixelRect utc_offset{};
        PixelRect timezone_down{};
        PixelRect timezone_up{};
        PixelRect sync{};
        PixelRect smart_night{};
        PixelRect digits_panel{};
        PixelRect zone_panel{};
        PixelRect zone_title{};
    } clock{};

    struct Prism {
        PixelRect enabled{};
        PixelRect mirror_h{};
        PixelRect mirror_v{};
        PixelRect panel{};
        PixelRect preview{};
        PixelRect viewport_down{};
        PixelRect viewport_up{};
        PixelRect viewport_title{};
        PixelRect viewport_value{};
    } prism{};
};

inline constexpr MenuGeometry square_menu_geometry{
    .header = {
        .band = {12, 12, 456, 76},
        .title = {158, 12, 222, 76},
        .back = {12, 12, 146, 76},
        .close = {380, 12, 88, 76},
        .tabs = {{{12, 12, 114, 76}, {134, 12, 114, 76}, {256, 12, 114, 76}}},
        .notice = {24, 94, 432, 46},
    },
    .biology = {
        .actions = {12, 366, 456, 100},
        .release = {12, 366, 146, 100},
        .add = {322, 366, 146, 100},
        .count = {168, 366, 144, 100},
        .detail = {98, 138, 284, 216},
        .specimen = {128, 192, 224, 112},
        .name = {105, 150, 270, 42},
        .caption = {104, 318, 272, 30},
        .card = {12, 138, 456, 216},
        .reticle = {22, 148, 436, 196},
        .points = {16, 100, 210, 32},
        .capacity = {238, 100, 226, 32},
        .locked_specimen = {155, 192, 170, 78},
        .locked_lore = {106, 269, 268, 50},
        .hidden_lore = {108, 212, 264, 96},
        .wings = {{{12, 138, 86, 216}, {382, 138, 86, 216}}},
    },
    .archive = {
        .main_card = {12, 100, 456, 134},
        .specimen = {26, 115, 124, 102},
        .title = {166, 111, 288, 36},
        .lore = {166, 150, 288, 78},
        .empty_card = {12, 248, 456, 218},
        .empty_label = {24, 248, 432, 218},
        .readouts = {{{12, 246, 456, 60}, {12, 316, 456, 60}, {12, 386, 456, 60}}},
        .short_readouts = {{{12, 246, 456, 40}, {12, 292, 456, 40}, {12, 338, 456, 40}}},
        .previous = {12, 392, 142, 76},
        .next = {326, 392, 142, 76},
        .index = {154, 392, 172, 76},
    },
    .scape = {
        .panel = {12, 100, 456, 174},
        .weed_label = {28, 111, 220, 36},
        .weed_meter = {28, 152, 424, 20},
        .weed_count = {252, 111, 200, 36},
        .actions = {{{24, 184, 136, 78}, {172, 184, 136, 78}, {320, 184, 136, 78}}},
        .themes = {{{12, 286, 222, 86}, {246, 286, 222, 86}, {12, 382, 222, 86}, {246, 382, 222, 86}}},
    },
    .system = {
        .cards = {{{12, 100, 302, 84}, {12, 192, 302, 84}}},
        .labels = {{{32, 110, 260, 30}, {32, 202, 260, 30}}},
        .values = {{{32, 143, 260, 30}, {32, 235, 260, 30}}},
        .enable = {{{328, 100, 140, 84}, {328, 192, 140, 84}}},
        .brightness = {{{120, 383, 78, 70}, {206, 383, 78, 70}, {292, 383, 78, 70}, {378, 383, 78, 70}}},
        .sonar = {328, 284, 140, 84},
        .narrow_network = {12, 284, 302, 84},
        .network = {12, 284, 456, 84},
        .brightness_card = {12, 376, 456, 84},
        .brightness_label = {32, 383, 84, 34},
        .brightness_value = {32, 419, 84, 30},
    },
    .clock = {
        .enabled = {201, 102, 78, 76},
        .hour_up = {12, 102, 184, 76},
        .hour_down = {12, 266, 184, 76},
        .minute_up = {284, 102, 184, 76},
        .minute_down = {284, 266, 184, 76},
        .digits = {12, 178, 456, 88},
        .utc_offset = {98, 415, 144, 33},
        .timezone_down = {22, 374, 76, 80},
        .timezone_up = {242, 374, 76, 80},
        .sync = {201, 266, 78, 76},
        .smart_night = {340, 362, 128, 104},
        .zone_panel = {12, 362, 316, 104},
        .zone_title = {98, 379, 144, 36},
    },
    .prism = {
        .mirror_h = {12, 266, 222, 90},
        .mirror_v = {246, 266, 222, 90},
        .panel = {12, 368, 456, 98},
        .preview = {12, 100, 456, 152},
        .viewport_down = {24, 378, 112, 78},
        .viewport_up = {344, 378, 112, 78},
        .viewport_title = {136, 379, 208, 34},
        .viewport_value = {136, 414, 208, 43},
    },
};

inline constexpr std::array<PixelRect, 3> square_battery_tabs{{
    {12, 12, 86, 76}, {106, 12, 86, 76}, {200, 12, 86, 76},
}};
inline constexpr PixelRect square_battery{286, 12, 94, 76};

inline constexpr MenuGeometry round_menu_geometry{
    .header = {
        .band = {102, 24, 262, 38},
        .title = {102, 24, 262, 38},
        .system_network = {95, 369, 200, 54},
        .network_signal = {112, 386, 24, 18},
        .network_title = {143, 373, 147, 22},
        .network_caption = {143, 394, 143, 22},
        .system_close = {304, 369, 67, 54},
        .navigation = {135, 369, 196, 64},
        .telemetry = {125, 30, 216, 34},
        .tabs = {{{88, 68, 90, 62}, {188, 68, 90, 62}, {288, 68, 90, 62}}},
        .notice = {104, 17, 258, 51},
    },
    .biology = {
        .actions = {68, 280, 330, 78},
        .release = {68, 280, 112, 78},
        .add = {286, 280, 112, 78},
        .count = {188, 280, 90, 78},
        .detail = {94, 142, 278, 128},
        .specimen = {150, 187, 166, 54},
        .name = {112, 151, 242, 32},
        .caption = {104, 241, 258, 27},
        .reticle = {102, 150, 262, 112},
        .hidden_lore = {108, 184, 250, 76},
        .wings = {{{28, 152, 64, 114}, {374, 152, 64, 114}}},
    },
    .archive = {
        .main_card = {64, 78, 338, 276},
        .specimen = {149, 126, 168, 67},
        .title = {84, 86, 298, 42},
        .lore = {83, 212, 300, 86},
        .empty_label = {82, 300, 302, 40},
        .readouts = {{{79, 197, 308, 34}, {79, 233, 308, 34}, {79, 269, 308, 34}}},
        .previous = {26, 174, 60, 96},
        .next = {380, 174, 60, 96},
        .index = {173, 316, 120, 34},
    },
    .scape = {
        .weed_label = {66, 132, 64, 33},
        .weed_meter = {125, 138, 125, 22},
        .weed_count = {253, 132, 147, 33},
        .actions = {{{56, 168, 112, 64}, {177, 168, 112, 64}, {298, 168, 112, 64}}},
        .themes = {{{64, 242, 166, 60}, {236, 242, 166, 60}, {64, 308, 166, 60}, {236, 308, 166, 60}}},
    },
    .system = {
        .cards = {{{58, 142, 170, 104}, {238, 142, 170, 104}, {58, 256, 170, 104}, {238, 256, 170, 104}}},
        .labels = {{{82, 159, 128, 38}, {262, 159, 128, 38}, {82, 273, 128, 38}, {262, 273, 128, 38}}},
        .values = {{{82, 200, 128, 38}, {262, 200, 128, 38}, {82, 314, 128, 38}, {262, 314, 128, 38}}},
        .leds = {{{67, 162, 5, 64}, {247, 162, 5, 64}, {67, 276, 5, 64}}},
        .segments = {{{354, 283, 8, 18}, {366, 283, 8, 18}, {378, 283, 8, 18}}},
    },
    .clock = {
        .enabled = {90, 74, 139, 64},
        .hour_up = {55, 145, 72, 62},
        .hour_down = {55, 215, 72, 62},
        .minute_up = {339, 145, 72, 62},
        .minute_down = {339, 215, 72, 62},
        .digits = {132, 162, 202, 72},
        .utc_offset = {132, 236, 202, 34},
        .timezone_down = {66, 292, 76, 64},
        .timezone_up = {324, 292, 76, 64},
        .sync = {150, 292, 166, 64},
        .smart_night = {237, 74, 139, 64},
    },
    .prism = {
        .enabled = {102, 74, 262, 64},
        .mirror_h = {56, 150, 170, 76},
        .mirror_v = {240, 150, 170, 76},
        .panel = {64, 236, 338, 126},
        .preview = {172, 239, 122, 119},
        .viewport_down = {70, 253, 96, 72},
        .viewport_up = {300, 253, 96, 72},
    },
};

inline constexpr MenuGeometry ultrawide_menu_geometry{
    .header = {
        .band = {6, 4, 628, 46},
        .title = {142, 4, 188, 46},
        .back = {6, 4, 120, 46},
        .close = {558, 4, 76, 46},
        .short_telemetry = {336, 4, 102, 46},
        .sonar = {444, 4, 104, 46},
        .telemetry = {336, 4, 212, 46},
        .tabs = {{{6, 4, 102, 46}, {114, 4, 102, 46}, {222, 4, 102, 46}}},
        .notice = {336, 8, 212, 38},
    },
    .biology = {
        .actions = {140, 100, 186, 58},
        .release = {140, 100, 62, 58},
        .add = {264, 100, 62, 58},
        .count = {202, 100, 62, 58},
        .detail = {8, 58, 124, 106},
        .specimen = {21, 72, 98, 62},
        .name = {142, 58, 136, 38},
        .caption = {276, 58, 48, 38},
        .card = {6, 56, 328, 110},
        .reticle = {14, 64, 112, 94},
        .detail_link = {14, 136, 112, 24},
    },
    .filmstrip = {
        .rail = {586, 56, 48, 110},
        .rail_arrow = {586, 77, 48, 41},
        .page_index = {586, 127, 48, 26},
        .slots = {{{342, 56, 75, 110}, {423, 56, 75, 110}, {504, 56, 75, 110}}},
        .art = {{{344, 79, 71, 44}, {425, 79, 71, 44}, {506, 79, 71, 44}}},
        .names = {{{344, 131, 71, 27}, {425, 131, 71, 27}, {506, 131, 71, 27}}},
        .badges = {{{393, 60, 20, 20}, {474, 60, 20, 20}, {555, 60, 20, 20}}},
    },
    .archive = {
        .main_card = {6, 56, 246, 110},
        .specimen = {13, 73, 98, 76},
        .title = {260, 66, 374, 30},
        .lore = {116, 68, 128, 90},
        .empty_card = {260, 56, 374, 110},
        .empty_label = {260, 100, 374, 50},
        .profile_head = {276, 61, 342, 30},
        .profile_name = {435, 61, 183, 30},
        .readouts = {{{276, 63, 190, 26}, {276, 89, 190, 26}, {276, 115, 190, 26}}},
        .previous = {472, 104, 54, 52},
        .next = {572, 104, 54, 52},
        .index = {526, 104, 46, 52},
    },
    .scape = {
        .panel = {6, 56, 282, 110},
        .weed_label = {18, 63, 150, 26},
        .weed_meter = {18, 90, 258, 10},
        .weed_count = {114, 63, 162, 26},
        .actions = {{{16, 106, 84, 54}, {106, 106, 84, 54}, {196, 106, 84, 54}}},
        .themes = {{{296, 56, 166, 52}, {468, 56, 166, 52}, {296, 114, 166, 52}, {468, 114, 166, 52}}},
    },
    .system = {
        .cards = {{{6, 56, 154, 110}, {166, 56, 152, 110}}},
        .labels = {{{15, 61, 133, 34}, {175, 61, 133, 34}}},
        .values = {{{15, 61, 135, 34}, {175, 61, 133, 34}}},
        .enable = {{{12, 102, 64, 56}, {172, 102, 64, 56}}},
        .open = {{{80, 102, 74, 56}, {240, 102, 72, 56}}},
        .brightness = {{{486, 102, 34, 56}, {522, 102, 34, 56}, {558, 102, 34, 56}, {594, 102, 34, 56}}},
        .network = {324, 56, 150, 110},
        .brightness_card = {480, 56, 154, 110},
        .brightness_label = {488, 61, 136, 34},
        .brightness_value = {488, 61, 136, 34},
    },
    .clock = {
        .enabled = {492, 56, 142, 52},
        .hour_up = {12, 57, 71, 52},
        .hour_down = {12, 113, 71, 52},
        .minute_up = {233, 57, 71, 52},
        .minute_down = {233, 113, 71, 52},
        .digits = {83, 56, 150, 110},
        .utc_offset = {318, 59, 166, 39},
        .timezone_down = {324, 100, 74, 62},
        .timezone_up = {404, 100, 74, 62},
        .sync = {492, 114, 142, 52},
        .digits_panel = {6, 56, 304, 110},
        .zone_panel = {318, 56, 166, 110},
    },
    .prism = {
        .mirror_h = {292, 56, 122, 52},
        .mirror_v = {292, 114, 122, 52},
        .panel = {422, 56, 212, 110},
        .preview = {6, 56, 278, 110},
        .viewport_down = {432, 102, 92, 56},
        .viewport_up = {532, 102, 92, 56},
        .viewport_value = {422, 60, 212, 36},
    },
};

inline constexpr int round_drawer_radius = 224;

struct MenuLayout {
    BoardLayout scale;
#ifdef ESP_PLATFORM
    static constexpr bool round = active_board_profile.ui.menu_layout == MENU_LAYOUT_ROUND_SINGLE_CARD;
    static constexpr bool wide = active_board_profile.ui.menu_layout == MENU_LAYOUT_WIDE_4COL;
    static constexpr bool compact = active_board_profile.ui.compact;
    static constexpr bool compact_square = active_board_profile.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE;
#else
    bool round;
    bool wide;
    bool compact_square;
#endif

    const MenuGeometry& geometry() const
    {
        return round ? round_menu_geometry : wide ? ultrawide_menu_geometry : square_menu_geometry;
    }

    PixelRect at(PixelRect area) const { return scale.rect(area.x, area.y, area.w, area.h); }

    PixelRect drawer() const
    {
        if (compact_square) {
            return {0, 0, scale.w, scale.h};
        }
        if (round) {
            const int margin = scale.board.ui.ref_width / 2 - round_drawer_radius;
            return scale.rect(margin, margin, 2 * round_drawer_radius, 2 * round_drawer_radius);
        }
        return wide ? scale.rect(2, 2, 636, 168) : scale.rect(6, 6, 468, 468);
    }

    PixelRect pair_code() const
    {
        constexpr int width = 198;
        constexpr int height = 115;
        const auto& ui = scale.board.ui;
        return scale.rect((ui.ref_width - width) / 2, (ui.ref_height - height) / 2, width, height);
    }

    int drawer_radius() const { return compact_square ? 0 : round ? drawer().w / 2 : wide ? 8 : 12; }

    int radius() const { return round ? 16 : wide ? 6 : 8; }
};

inline MenuLayout menu_layout(const BoardProfile& board, int w, int h)
{
#ifdef ESP_PLATFORM
    return {{board, w, h}};
#else
    return {{board, w, h}, board.ui.menu_layout == MENU_LAYOUT_ROUND_SINGLE_CARD,
            board.ui.menu_layout == MENU_LAYOUT_WIDE_4COL,
            board.ui.menu_layout == MENU_LAYOUT_COMPACT_SQUARE};
#endif
}

}
