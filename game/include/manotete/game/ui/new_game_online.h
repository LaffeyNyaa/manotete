#ifndef MANO_GAME_UI_NEW_GAME_ONLINE_H
#define MANO_GAME_UI_NEW_GAME_ONLINE_H

#include "manotete/game/ui/new_game_online_types.h"
#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_lobby_host mano_lobby_host_t;
typedef struct mano_new_game_state mano_new_game_state_t;

/// Drops the cloned voice and online API dialogs at once, for leaving the
/// screen.
void mano_new_game_online_close_voices(const mano_lobby_host_t *host,
                                       const mano_new_game_state_t *state);

#endif // MANO_GAME_UI_NEW_GAME_ONLINE_H
