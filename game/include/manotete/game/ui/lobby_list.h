#ifndef MANO_GAME_UI_LOBBY_LIST_H
#define MANO_GAME_UI_LOBBY_LIST_H

#include <stdbool.h>

#include "manotete/game/ui/state_join.h"

/// Whether the add or delete dialog is open or still fading, so the page behind
/// it must not take input.
bool mano_server_dialogs_open(const mano_join_state_t *view);

#endif // MANO_GAME_UI_LOBBY_LIST_H
