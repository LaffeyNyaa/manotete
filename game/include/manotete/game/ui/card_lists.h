#ifndef MANO_GAME_UI_CARD_LISTS_H
#define MANO_GAME_UI_CARD_LISTS_H

#include "manotete/game/ui/card_list_page.h"

typedef struct mano_game mano_game_t;

/// Draws the character selection list of the character editor.
void mano_card_lists_draw_character_list(const mano_game_t *game,
                                         const mano_card_list_page_t *view);

/// Draws the map selection list of the map editor.
void mano_card_lists_draw_map_list(const mano_game_t *game,
                                   const mano_card_list_page_t *view);

/// @return The fixed specification of the character list page.
const mano_card_list_spec_t *mano_card_lists_character_spec(void);

/// @return The fixed specification of the map list page.
const mano_card_list_spec_t *mano_card_lists_map_spec(void);

#endif // MANO_GAME_UI_CARD_LISTS_H
