#ifndef MANO_GAME_UI_MAP_EDIT_OVERLAYS_H
#define MANO_GAME_UI_MAP_EDIT_OVERLAYS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_page.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;
typedef struct mano_map_editor_state mano_map_editor_state_t;

/// Draws the storey dropdown over the canvas and updates the shown storey.
void mano_map_edit_draw_floor_dropdown(const mano_frame_t *frame,
                                       mano_map_editor_state_t *editor,
                                       mano_map_state_t *view,
                                       const mano_map_layout_t *layout,
                                       bool assets_ready, const float *floors,
                                       size_t floor_count);

/// Draws the world coordinate readout for the pointer position.
void mano_map_edit_draw_coordinates(const mano_frame_t *frame,
                                    const mano_map_layout_t *layout,
                                    const mano_map_editor_state_t *editor,
                                    float unit, bool assets_ready);

/// Draws the canvas context menu for adding or deleting a scene.
void mano_map_edit_draw_context_menu(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     mano_map_editor_state_t *editor,
                                     const mano_map_state_t *view,
                                     mano_map_t *map_data,
                                     const mano_map_layout_t *layout);

/// Draws the music modal, the delete confirmation and the package message.
void mano_map_edit_draw_modals(const mano_game_t *game,
                               const mano_frame_t *frame,
                               mano_map_state_t *view);

#endif // MANO_GAME_UI_MAP_EDIT_OVERLAYS_H
