#ifndef MANO_GAME_UI_NEW_GAME_ROLES_H
#define MANO_GAME_UI_NEW_GAME_ROLES_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_lobby_host mano_lobby_host_t;
typedef struct mano_new_game_state mano_new_game_state_t;

/// Starts fading out the role add dialog; its state is released once the fade
/// ends.
void mano_new_game_roles_close_role_add_modal(mano_new_game_state_t *state);

/// Draws the role add dialog above the role list while it is open or still
/// fading out.
void mano_new_game_roles_draw_role_add_modal(const mano_frame_t *frame,
                                             const mano_game_t *game,
                                             mano_new_game_state_t *state);

/// Draws the host role list modal while it is open or still fading out.
void mano_new_game_roles_draw_role_modal(const mano_lobby_host_t *host,
                                         mano_frame_t *frame,
                                         mano_new_game_state_t *state);

#endif // MANO_GAME_UI_NEW_GAME_ROLES_H
