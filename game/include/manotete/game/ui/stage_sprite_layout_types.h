#ifndef MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H
#define MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui {
/// Where one sprite box is centred horizontally and the width/height ratio it
/// is sized by; bundled because both are floats and swapping one for the other
/// silently warps the sprite.
struct sprite_fit {
    float center_x = 0.0F;
    float aspect = 1.0F;
};

/// Where one sprite is painted and how faded; bundled because a column and a
/// fade are both floats and swapping them just dims a wrong sprite.
struct sprite_paint {
    float center_x = 0.0F;
    float opacity = 1.0F;
};

/// The two images one sprite swap animates between, in the form a stage blends:
/// a side whose image never reached VRAM stays `engine::gpu::texture_none`, and
/// each side carries its own size and humanoid rule, because an expression can
/// move the box.
struct stage_sprite_pair {
    engine::gpu::texture_id previous = engine::gpu::texture_none;
    engine::gpu::texture_id current = engine::gpu::texture_none;
    float previous_width = 0.0F;
    float previous_height = 0.0F;
    float current_width = 0.0F;
    float current_height = 0.0F;
    sprite_paint paint;
    bool previous_humanoid = true;
    bool current_humanoid = true;

    /// How far the change has come, as the share of the incoming image.
    float fade = 1.0F;
};

/// A sprite change to build into a blend pair; bundled because the two image
/// sides and the two humanoid flags would otherwise be interchangeable.
struct sprite_change {
    const stage_image *previous = nullptr;
    const stage_image *current = nullptr;
    sprite_paint paint;
    bool previous_humanoid = true;
    bool current_humanoid = true;
    float fade = 1.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H
