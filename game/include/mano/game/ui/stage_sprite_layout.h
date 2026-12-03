#pragma once

#include "mano/engine/ui/types.h"

#include "mano/game/play/stage_motion.h"

namespace mano::game::ui {

/** One standing sprite's box for a viewport: the width follows the image's
    width/height ratio, never its pixel dimensions, so two images with the same
    ratio always show at the same size. A humanoid sprite keeps the authored
    full-height, top-anchored display; a wide non-humanoid image is fitted
    inside a smaller box and centred vertically, so it never fills the screen.
 */
inline engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                         float center_x, float aspect) {
    if (aspect <= 0.0f) {
        aspect = 1.0f;
    }

    const bool non_humanoid =
        aspect > play::stage_motion::sprite_non_humanoid_aspect;

    float height = viewport.h * play::stage_motion::sprite_scale;
    float top = viewport.h * play::stage_motion::sprite_top_gap;

    if (non_humanoid) {
        height = viewport.h * play::stage_motion::sprite_non_humanoid_height;
    }

    float width = height * aspect;

    if (non_humanoid &&
        width > viewport.w * play::stage_motion::sprite_non_humanoid_width) {
        width = viewport.w * play::stage_motion::sprite_non_humanoid_width;
        height = width / aspect;
    }

    if (non_humanoid) {
        top = (viewport.h - height) * 0.5f;
    }

    return {viewport.w * center_x - width * 0.5f, top, width, height};
}

} // namespace mano::game::ui
