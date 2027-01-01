#ifndef MANO_GAME_UI_SERVER_ADDRESS_DIALOG_H
#define MANO_GAME_UI_SERVER_ADDRESS_DIALOG_H

#include "manotete/engine/ui/rect.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/state_join.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;

/// Draws the hint line under the add-server address field, or the error when
/// present.
void mano_server_address_dialog_draw_add_error(const mano_frame_t *frame,
                                               const mano_join_state_t *view,
                                               mano_rect_t box, float opacity);

/// Validates and saves the typed address, closing the dialog on success or
/// recording the rejection on `view`.
/// @return The server edit outcome.
mano_server_edit_t
mano_server_address_dialog_submit_address(const mano_game_t *game,
                                          mano_join_state_t *view);

#endif // MANO_GAME_UI_SERVER_ADDRESS_DIALOG_H
