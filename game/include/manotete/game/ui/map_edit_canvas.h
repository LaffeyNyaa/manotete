#ifndef MANO_GAME_UI_MAP_EDIT_CANVAS_H
#define MANO_GAME_UI_MAP_EDIT_CANVAS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_page.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;

/// Syncs the metadata buffers and the sorted storey list.
void mano_map_edit_sync_meta(const mano_game_t *game, mano_map_state_t *view,
                             mano_map_editor_state_t *editor,
                             const mano_map_t *map_data);

/// Rebuilds the card and link state the canvas draws from the edited map.
void mano_map_edit_canvas_sync_canvas(const mano_frame_t *frame,
                                      mano_map_state_t *view,
                                      const mano_map_editor_state_t *editor,
                                      const mano_map_t *map_data);

/// Draws the canvas panel, its clipped cards and links, and the loading cover.
void mano_map_edit_canvas_draw_body(const mano_game_t *game,
                                    const mano_frame_t *frame,
                                    const mano_map_state_t *view,
                                    const mano_map_layout_t *layout,
                                    const mano_canvas_camera_t *camera,
                                    bool assets_ready, bool has_hovered,
                                    size_t hovered, bool card_pressed);

#endif // MANO_GAME_UI_MAP_EDIT_CANVAS_H
