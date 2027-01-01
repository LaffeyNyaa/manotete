#ifndef MANO_GAME_UI_PLAY_NOTICES_VIEW_H
#define MANO_GAME_UI_PLAY_NOTICES_VIEW_H

#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;

/// Copies every unread room notice into the view's notice stack.
void mano_play_notices_view_refresh(mano_play_notices_view_state_t *view,
                                    const mano_game_t *game);

#endif // MANO_GAME_UI_PLAY_NOTICES_VIEW_H
