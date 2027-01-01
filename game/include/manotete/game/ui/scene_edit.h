#ifndef MANO_GAME_UI_SCENE_EDIT_H
#define MANO_GAME_UI_SCENE_EDIT_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;
typedef struct mano_scene mano_scene_t;
typedef struct mano_scene_state mano_scene_state_t;
typedef struct mano_panel_block mano_panel_block_t;

/// Content width and scroll origin of the scene form.
typedef struct mano_scene_field_geometry {
    float content_w;
    float origin;
} mano_scene_field_geometry_t;

/// Advances the preview and adjacent-dialog fades and syncs a scene switch.
void mano_scene_edit_prepare(const mano_game_t *game, const mano_frame_t *frame,
                             const mano_scene_state_t *view,
                             const mano_map_editor_state_t *editor,
                             bool *blocking);

/// Handles Escape and the page header navigation back to the map editor.
void mano_scene_edit_navigation(const mano_game_t *game,
                                const mano_frame_t *frame,
                                mano_scene_state_t *view,
                                mano_map_editor_state_t *editor, bool blocking);

/// Draws the form rows of the scene editor inside the scroll region.
void mano_scene_edit_draw_fields(const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 const mano_scene_state_t *view,
                                 const mano_map_t *map_data, mano_scene_t *item,
                                 const mano_scene_field_geometry_t *geometry,
                                 const mano_panel_block_t *covered);

#endif // MANO_GAME_UI_SCENE_EDIT_H
