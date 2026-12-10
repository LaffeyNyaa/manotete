#pragma once

#include "manotete/engine/ui/types.h"
#include "manotete/game/play/stage_motion.h"

namespace manotete::game::ui {

/** One standing sprite's box for a viewport: the width follows the image's
    width/height ratio, never its pixel dimensions, so two images with the same
    ratio always show at the same size. A character marked humanoid keeps the
    authored full-height, top-anchored display; one not marked humanoid is a
    whole picture, fitted inside a smaller box and centred vertically, so it
    never fills the screen.
 */
engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  float center_x, float aspect, bool humanoid);

} // namespace manotete::game::ui
