#ifndef MANO_GAME_UI_MAP_SCENE_MENU_H
#define MANO_GAME_UI_MAP_SCENE_MENU_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;

/// Draws one context menu row and reports whether it was clicked.
bool mano_map_scene_menu_item(const mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t area, const char *text,
                              size_t text_size, float opacity);

/// Appends a scene at the spot the menu was opened on, adopting it as the
/// spawn while the map still has none.
void mano_map_scene_menu_add_scene(const mano_game_t *game, mano_map_t *target,
                                   mano_map_editor_state_t *editor);

/// Hands the scene deletion over to the shared confirm dialog.
void mano_map_scene_menu_open_delete(const mano_game_t *game,
                                     mano_map_editor_state_t *editor);

#endif // MANO_GAME_UI_MAP_SCENE_MENU_H
