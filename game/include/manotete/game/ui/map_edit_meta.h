#ifndef MANO_GAME_UI_MAP_EDIT_META_H
#define MANO_GAME_UI_MAP_EDIT_META_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_page.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;

/// Draws the metadata column: name, thumbnail, music, spawn and background.
void mano_map_edit_draw_meta(const mano_game_t *game, const mano_frame_t *frame,
                             const mano_map_state_t *view,
                             const mano_map_editor_state_t *editor,
                             const mano_map_layout_t *layout,
                             mano_map_t *map_data, bool assets_ready);

#endif // MANO_GAME_UI_MAP_EDIT_META_H
