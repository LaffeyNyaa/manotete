#ifndef MANO_GAME_UI_OVERLAY_DRAWER_H
#define MANO_GAME_UI_OVERLAY_DRAWER_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;

/// The hud readout, the busy progress dialog and the error dialog the game
/// draws over every screen, all from the one overlay state.
void mano_overlay_drawer_draw_hud(mano_game_t *game,
                                  mano_overlay_state_t *state);

void mano_overlay_drawer_draw_busy(mano_game_t *game,
                                   mano_overlay_state_t *state);

void mano_overlay_drawer_draw_error(mano_game_t *game,
                                    mano_overlay_state_t *state,
                                    bool interactive);

void mano_overlay_drawer_draw_error_text(mano_frame_t *frame,
                                         const mano_overlay_state_t *state,
                                         mano_rect_t content,
                                         mano_text_style_t *style,
                                         float *text_width, float *text_height,
                                         float alpha);

void mano_overlay_drawer_draw_error_button(mano_game_t *game,
                                           mano_frame_t *frame,
                                           mano_rect_t content,
                                           bool interactive, float alpha);

#endif // MANO_GAME_UI_OVERLAY_DRAWER_H
