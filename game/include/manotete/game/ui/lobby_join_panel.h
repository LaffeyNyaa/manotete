#ifndef MANO_GAME_UI_LOBBY_JOIN_PANEL_H
#define MANO_GAME_UI_LOBBY_JOIN_PANEL_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/lobby_join_panel_types.h"

typedef struct mano_frame mano_frame_t;

typedef struct mano_game mano_game_t;

typedef struct mano_join_state mano_join_state_t;

typedef struct mano_session mano_session_t;

/// Falls a stale join view back to the list.
void mano_lobby_join_panel_reset_view(mano_join_state_t *view);

/// Draws the waiting status of a connecting session.
void mano_lobby_join_panel_draw_connecting(const mano_frame_t *frame,
                                           mano_rect_t content, float opacity);

/// Draws why the session closed and the button that returns to the list.
void mano_lobby_join_panel_draw_failed(const mano_game_t *game,
                                       mano_join_state_t *view,
                                       const mano_session_t *current,
                                       mano_rect_t content, float opacity);

/// Keeps the join panel faded with the desired variant, switching views only
/// between frames where it is fully transparent.
void mano_lobby_join_panel_advance_view(const mano_game_t *game,
                                        mano_join_state_t *view, int wanted,
                                        float delta);

/// Draws the connecting, preview or failure panel over the join screen.
void mano_lobby_join_panel_draw_joined_panel(const mano_game_t *game,
                                             const mano_join_state_t *view,
                                             const mano_frame_t *frame,
                                             mano_lobby_join_variant_t shown,
                                             float opacity);

/// Draws the add and delete server dialogs the join view carries.
void mano_lobby_join_panel_draw_server_dialogs(const mano_game_t *game,
                                               const mano_frame_t *frame,
                                               const mano_join_state_t *view);

#endif // MANO_GAME_UI_LOBBY_JOIN_PANEL_H
