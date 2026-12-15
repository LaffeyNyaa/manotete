#ifndef MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
#define MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H

#include "manotete/engine/ui/types.h"
#include "manotete/game/play/stage_motion.h"

namespace manotete::game::ui {
/** Where one sprite box is centred horizontally and the width/height ratio it
    is sized by; bundled because both are floats and swapping one for the other
    silently warps the sprite. */
struct sprite_fit {
    float center_x = 0.0F;
    float aspect = 1.0F;
};

/** Where one sprite is painted and how faded; bundled because a column and a
    fade are both floats and swapping them just dims a wrong sprite. */
struct sprite_paint {
    float center_x = 0.0F;
    float opacity = 1.0F;
};

/** One standing sprite's box for a viewport: the width follows the image's
    width/height ratio, never its pixel dimensions, so two images with the same
    ratio always show at the same size. A character marked humanoid keeps the
    authored full-height, top-anchored display; one not marked humanoid is a
    whole picture, fitted inside a smaller box and centred vertically, so it
    never fills the screen.
 */
engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  const sprite_fit &fit, bool humanoid);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_H
