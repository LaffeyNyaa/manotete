#include "manotete/game/ui/stage_sprite_layout.h"

#include "manotete/engine/ui/types.h"
#include "manotete/game/play/stage_motion.h"

namespace manotete::game::ui {
engine::ui::rect stage_sprite_box(const engine::ui::rect &viewport,
                                  const sprite_fit &fit, bool humanoid) {
    float aspect = fit.aspect;

    if (aspect <= 0.0f) {
        aspect = 1.0f;
    }

    float height = viewport.h * play::stage_motion::sprite_scale;
    float top = viewport.y + (viewport.h * play::stage_motion::sprite_top_gap);

    if (!humanoid) {
        height = viewport.h * play::stage_motion::sprite_non_humanoid_height;
    }

    float width = height * aspect;

    if (!humanoid &&
        width > viewport.w * play::stage_motion::sprite_non_humanoid_width) {
        width = viewport.w * play::stage_motion::sprite_non_humanoid_width;
        height = width / aspect;
    }

    if (!humanoid) {
        top = viewport.y + ((viewport.h - height) * 0.5f);
    }

    return {
        .x = viewport.x + (viewport.w * fit.center_x) - (width * 0.5f),
        .y = top,
        .w = width,
        .h = height,
    };
}
} // namespace manotete::game::ui
