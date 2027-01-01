#ifndef MANO_GAME_UI_STAGE_SPRITE_LAYOUT_H
#define MANO_GAME_UI_STAGE_SPRITE_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/play_view_types.h"
#include "manotete/game/ui/stage_sprite_layout_types.h"

/// One standing sprite's box for a viewport: the width follows the image's
/// width/height ratio, so two images with the same ratio show at the same size.
/// A humanoid sprite keeps the authored full-height, top-anchored display; a
/// non-humanoid one is a whole picture fitted inside a smaller centered box.
mano_rect_t mano_stage_sprite_box(mano_rect_t viewport, mano_sprite_fit_t fit,
                                  bool humanoid);

/// Builds the pair of images one sprite change blends; a side whose image is
/// null or never reached VRAM stays empty.
mano_stage_sprite_pair_t
mano_stage_make_sprite_pair(const mano_sprite_change_t *change);

/// Paints an expression change in one command that blends the two images pixel
/// by pixel, so a pixel both pictures cover stays opaque and the stage behind
/// never shows through a character mid-fade.
void mano_stage_sprite_change(const mano_draw_list_t *draw,
                              mano_rect_t viewport,
                              const mano_stage_sprite_pair_t *sprites);

/// Paints the stage background covering the viewport and keeping its ratio;
/// does nothing while the image has not reached VRAM.
void mano_stage_draw_background(const mano_draw_list_t *draw,
                                mano_rect_t viewport,
                                const mano_play_stage_image_t *background);

#endif // MANO_GAME_UI_STAGE_SPRITE_LAYOUT_H
