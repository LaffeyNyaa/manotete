#ifndef MANO_GAME_UI_LOBBY_JOIN_PANEL_H
#define MANO_GAME_UI_LOBBY_JOIN_PANEL_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_join_state mano_join_state_t;
typedef struct mano_session mano_session_t;

/// Which panel the join screen shows while a session is pending.
typedef enum mano_lobby_join_variant {
    MANO_LOBBY_JOIN_VARIANT_FORM = 0,
    MANO_LOBBY_JOIN_VARIANT_CONNECTING,
    MANO_LOBBY_JOIN_VARIANT_PREVIEW,
    MANO_LOBBY_JOIN_VARIANT_FAILED
} mano_lobby_join_variant_t;

/// Two side-by-side button boxes, bundled because two adjacent rects can
/// silently trade places at a call site.
typedef struct mano_lobby_join_button_pair {
    mano_rect_t first;
    mano_rect_t second;
} mano_lobby_join_button_pair_t;

/// Falls a stale join view back to the list.
void mano_lobby_join_panel_reset_view(mano_join_state_t *view);

/// Draws the waiting status of a connecting session.
void mano_lobby_join_panel_draw_connecting(mano_frame_t *frame,
                                           mano_rect_t content, float opacity);

/// Draws why the session closed and the button that returns to the list.
void mano_lobby_join_panel_draw_failed(mano_game_t *game,
                                       mano_join_state_t *view,
                                       mano_session_t *current,
                                       mano_rect_t content, float opacity);

/// Keeps the join panel faded with the desired variant, switching views only
/// between frames where it is fully transparent.
void mano_lobby_join_panel_advance_view(mano_game_t *game,
                                        mano_join_state_t *view, int wanted,
                                        float delta);

/// Draws the connecting, preview or failure panel over the join screen.
void mano_lobby_join_panel_draw_joined_panel(mano_game_t *game,
                                             mano_join_state_t *view,
                                             mano_frame_t *frame,
                                             mano_lobby_join_variant_t shown,
                                             float opacity);

/// Draws the add and delete server dialogs the join view carries.
void mano_lobby_join_panel_draw_server_dialogs(mano_game_t *game,
                                               mano_frame_t *frame,
                                               mano_join_state_t *view);

#endif // MANO_GAME_UI_LOBBY_JOIN_PANEL_H
