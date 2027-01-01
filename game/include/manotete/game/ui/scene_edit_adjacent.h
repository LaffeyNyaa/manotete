#ifndef MANO_GAME_UI_SCENE_EDIT_ADJACENT_H
#define MANO_GAME_UI_SCENE_EDIT_ADJACENT_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_scene mano_scene_t;
typedef struct mano_scene_state mano_scene_state_t;

/// Height the adjacent panel needs below `top` for `width`, so the screen can
/// size its scroll area before the panel draws.
float mano_scene_edit_adjacent_panel_height(const mano_frame_t *frame,
                                            const mano_scene_t *item,
                                            float width);

/// Draws the section title, add button, draggable neighbour rows and commits
/// the resulting reorder or removal.
void mano_scene_edit_draw_adjacent_panel(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view,
                                         const mano_map_t *map_data,
                                         mano_scene_t *item, mano_rect_t area,
                                         float top);

/// Draws the add-adjacent modal and commits its selection.
void mano_scene_edit_draw_adjacent_modal(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         const mano_scene_state_t *view);

/// Closes the add-adjacent dialog and clears its transient state.
void mano_scene_edit_close_adjacent_dialog(const mano_game_t *game,
                                           mano_scene_state_t *view);

#endif // MANO_GAME_UI_SCENE_EDIT_ADJACENT_H
