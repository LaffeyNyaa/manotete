#ifndef MANO_GAME_UI_CHARACTER_EDIT_H
#define MANO_GAME_UI_CHARACTER_EDIT_H

typedef struct mano_game mano_game_t;

/// Draws the whole character editor screen for `game`, allocating its view
/// state into `mano_game_character_view_slot` on first visit.
void mano_character_edit_host_draw(const mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_H
