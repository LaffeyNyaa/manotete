#ifndef MANO_GAME_UI_PLAY_HISTORY_VIEW_H
#define MANO_GAME_UI_PLAY_HISTORY_VIEW_H

#include "manotete/game/ui/play_view_types.h"

/// Hides the history panel and lets its fade run out.
void mano_play_history_view_hide(mano_play_history_view_state_t *view);

/// Releases the strings owned by the history layout.
void mano_play_history_view_release(mano_play_history_view_state_t *view);

#endif // MANO_GAME_UI_PLAY_HISTORY_VIEW_H
