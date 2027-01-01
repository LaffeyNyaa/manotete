#ifndef MANO_GAME_UI_NEW_GAME_VIEW_H
#define MANO_GAME_UI_NEW_GAME_VIEW_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/new_game_online_types.h"
#include "manotete/game/ui/new_game_view_types.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_new_game_state mano_new_game_state_t;

/// Draws the whole new-game screen, including its role and online modals.
void mano_new_game_view_draw(const mano_game_t *game);

/// Handles Escape inside the new-game screen; returns true when consumed.
bool mano_new_game_view_handle_escape(const mano_frame_t *frame,
                                      const mano_game_t *game,
                                      mano_new_game_state_t *state);

/// Draws the two panels and the footer of the new-game page.
void mano_new_game_view_draw_page(const mano_frame_t *frame,
                                  const mano_game_t *game,
                                  const mano_new_game_state_t *state,
                                  const mano_voice_row_state_t *rows,
                                  mano_new_game_page_flags_t flags);

#endif // MANO_GAME_UI_NEW_GAME_VIEW_H
