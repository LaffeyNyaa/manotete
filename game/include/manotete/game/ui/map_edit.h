#ifndef MANO_GAME_UI_MAP_EDIT_H
#define MANO_GAME_UI_MAP_EDIT_H

typedef struct mano_game mano_game_t;

/// Draws the whole map editor screen for `game`, allocating its view state into
/// `mano_game_map_view_slot` on first visit.
void mano_map_edit_host_draw(const mano_game_t *game);

#endif // MANO_GAME_UI_MAP_EDIT_H
