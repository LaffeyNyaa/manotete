#ifndef MANO_GAME_UI_NEW_GAME_HOST_FORM_H
#define MANO_GAME_UI_NEW_GAME_HOST_FORM_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/new_game_host_form_types.h"
#include "manotete/game/ui/new_game_online_types.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_new_game_state mano_new_game_state_t;

#define MANO_NEW_GAME_FORM_SECTION_HEIGHT 24.0F
#define MANO_NEW_GAME_FORM_ROW_GAP 8.0F

/// Copies the lobby's stored host settings into the form's text fields.
void mano_new_game_host_form_sync_form(const mano_game_t *game,
                                       const mano_new_game_state_t *state);

/// Commits the form's text fields back to the lobby's host settings.
void mano_new_game_host_form_store_form(const mano_game_t *game,
                                        const mano_new_game_state_t *state);

/// Draws the scrollable host settings panel.
void mano_new_game_host_form_draw(const mano_frame_t *frame,
                                  const mano_game_t *game,
                                  const mano_new_game_state_t *state,
                                  mano_rect_t panel,
                                  const mano_voice_row_state_t *rows);

#endif // MANO_GAME_UI_NEW_GAME_HOST_FORM_H
