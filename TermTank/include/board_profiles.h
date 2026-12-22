#pragma once

#include TT_BOARD_HEADER

inline constexpr const BoardProfile& active_board_profile = TT_BOARD_PROFILE;
static_assert(active_board_profile.scene.seaweed_clusters <= weed_slot_capacity(active_board_profile));
