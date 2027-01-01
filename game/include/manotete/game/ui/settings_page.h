#ifndef MANO_GAME_UI_SETTINGS_PAGE_H
#define MANO_GAME_UI_SETTINGS_PAGE_H

#include <stdbool.h>

typedef struct mano_game mano_game_t;
typedef struct mano_settings_state mano_settings_state_t;

/// Whether the tab fade has settled, so the page may take input.
bool mano_settings_page_settled(const mano_settings_state_t *state);

/// Draws the tab strip, the scrolling page body and the visible tab.
void mano_settings_page_draw(const mano_game_t *game,
                             mano_settings_state_t *state, bool settled);

#endif // MANO_GAME_UI_SETTINGS_PAGE_H
