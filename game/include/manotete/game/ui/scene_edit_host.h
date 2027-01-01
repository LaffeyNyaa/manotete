#ifndef MANO_GAME_UI_SCENE_EDIT_HOST_H
#define MANO_GAME_UI_SCENE_EDIT_HOST_H

typedef struct mano_game mano_game_t;

/// Draws the whole scene editor screen for `game`, allocating its view state
/// into `mano_game_scene_view_slot` on first visit.
void mano_scene_edit_host_draw(const mano_game_t *game);

#endif // MANO_GAME_UI_SCENE_EDIT_HOST_H
