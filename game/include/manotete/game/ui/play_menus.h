#ifndef MANO_GAME_UI_PLAY_MENUS_H
#define MANO_GAME_UI_PLAY_MENUS_H

#include "manotete/game/ui/play_view_types.h"

/// Closes every long option menu.
void mano_play_menus_close(mano_play_menus_state_t *state);

/// Releases the labels owned by the option rows.
void mano_play_menus_release(mano_play_menus_state_t *state);

#endif // MANO_GAME_UI_PLAY_MENUS_H
