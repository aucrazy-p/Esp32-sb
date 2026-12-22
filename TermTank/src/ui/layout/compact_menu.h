#pragma once

#include <array>

#include "compact_square.h"

namespace tt::layout::compact_menu {

inline constexpr std::array<PixelRect, 4> tiles{{
    {8, 72, 108, 64}, {124, 72, 108, 64},
    {8, 149, 108, 64}, {124, 149, 108, 64},
}};
inline constexpr PixelRect home_title{8, 10, 224, 52};

inline constexpr PixelRect specimen{64, 66, 112, 106};
inline constexpr PixelRect species_name{67, 69, 106, 19};
inline constexpr PixelRect species_art{68, 88, 104, 57};
inline constexpr PixelRect species_caption{67, 145, 106, 22};
inline constexpr PixelRect species_lore{67, 92, 106, 68};
inline constexpr PixelRect previous_species{4, 76, 56, 86};
inline constexpr PixelRect next_species{180, 76, 56, 86};
inline constexpr PixelRect previous_species_hit{0, 66, 64, 106};
inline constexpr PixelRect next_species_hit{176, 66, 64, 106};
inline constexpr PixelRect release{8, 173, 81, 65};
inline constexpr PixelRect stock{151, 173, 81, 65};

inline constexpr PixelRect unlock{8, 173, 224, 65};
inline constexpr PixelRect count{91, 173, 58, 65};

inline constexpr PixelRect archive_card{8, 68, 224, 103};
inline constexpr PixelRect archive_art{10, 86, 79, 62};
inline constexpr PixelRect archive_details{91, 69, 137, 100};
inline constexpr PixelRect archive_previous{8, 177, 64, 57};
inline constexpr PixelRect archive_next{168, 177, 64, 57};
inline constexpr PixelRect archive_previous_hit{0, 173, 76, 67};
inline constexpr PixelRect archive_next_hit{164, 173, 76, 67};
inline constexpr PixelRect archive_index{76, 177, 88, 57};
inline constexpr PixelRect empty_archive_card{8, 72, 224, 150};
inline constexpr PixelRect empty_archive_art{65, 78, 110, 55};
inline constexpr PixelRect empty_archive_label{16, 136, 208, 56};

inline constexpr PixelRect waterweed_count{8, 66, 224, 22};
inline constexpr std::array<PixelRect, 3> waterweed_actions{{
    {8, 89, 69, 62}, {85, 89, 69, 62}, {162, 89, 70, 62},
}};

inline constexpr PixelRect clock_enabled{8, 67, 108, 53};
inline constexpr PixelRect clock_sync{124, 67, 108, 53};
inline constexpr PixelRect clock_hour{8, 124, 108, 53};
inline constexpr PixelRect clock_minute{124, 124, 108, 53};
inline constexpr PixelRect clock_time{8, 124, 224, 53};
inline constexpr PixelRect clock_zone{8, 181, 224, 53};
inline constexpr PixelRect clock_readout{8, 71, 224, 74};
inline constexpr PixelRect clock_decrease{8, 153, 108, 67};
inline constexpr PixelRect clock_increase{124, 153, 108, 67};

inline constexpr PixelRect prism_readout{8, 70, 224, 98};

inline constexpr PixelRect pairing_card{8, 54, 224, 132};
inline constexpr PixelRect pairing_title{16, 63, 208, 25};
inline constexpr PixelRect pairing_digits{16, 91, 208, 53};
inline constexpr PixelRect pairing_validity{16, 150, 208, 24};

}
