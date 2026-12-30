#ifndef MANO_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H
#define MANO_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/play_view_types.h"

/// Where one sprite box is centered horizontally and the width/height ratio it
/// is sized by; bundled because both are floats and swapping one for the other
/// silently warps the sprite.
typedef struct mano_sprite_fit {
    float center_x;
    float aspect;
} mano_sprite_fit_t;

/// Where one sprite is painted and how faded.
typedef struct mano_sprite_paint {
    float center_x;
    float opacity;
} mano_sprite_paint_t;

/// The two images one sprite swap animates between, in the form a stage blends.
typedef struct mano_stage_sprite_pair {
    mano_texture_id_t previous;
    mano_texture_id_t current;
    float previous_width;
    float previous_height;
    float current_width;
    float current_height;
    mano_sprite_paint_t paint;
    bool previous_humanoid;
    bool current_humanoid;
    float fade;
} mano_stage_sprite_pair_t;

/// A sprite change to build into a blend pair.
typedef struct mano_sprite_change {
    const mano_play_stage_image_t *previous;
    const mano_play_stage_image_t *current;
    mano_sprite_paint_t paint;
    bool previous_humanoid;
    bool current_humanoid;
    float fade;
} mano_sprite_change_t;

#endif // MANO_GAME_UI_STAGE_SPRITE_LAYOUT_TYPES_H
