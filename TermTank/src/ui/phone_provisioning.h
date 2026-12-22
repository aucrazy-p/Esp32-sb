#pragma once

#include <optional>

#include "board_description.h"
#include "render/canvas_rgb565.h"
#include "sys/provisioning.h"
#include "theme_palettes.h"

namespace tt {

enum class ProvisionNavigation { Stay, NetworkList, CloseMenu, CancelTrial, Restart, Details, ShowCode, Retry };
enum class ProvisionPage { Code, Details, RetryCode };

void draw_phone_provisioning(Canvas& canvas, const BoardProfile& board, int w, int h, const ThemePalette& theme,
                             std::optional<Pixels> pressed, const ProvisionView& view, bool keyboard_available,
                             bool standalone_qr, ProvisionPage page, Translation tr);
ProvisionNavigation phone_provisioning_action(const BoardProfile& board, int w, int h, Pixels start, Pixels end,
                                              const ProvisionView& view, bool standalone_qr, ProvisionPage page);

}
