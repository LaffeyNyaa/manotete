#ifndef MANO_GAME_UI_MAP_EDIT_PAGE_H
#define MANO_GAME_UI_MAP_EDIT_PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/map_edit_layout.h"
#include "manotete/game/ui/map_edit_page_types.h"
#include "manotete/game/ui/map_links.h"

/// Largest background text a map holds; the editor buffer commits at most this
/// much minus one for the terminator.
#define MANO_MAP_BACKGROUND_CAPACITY 4096U

typedef struct mano_game mano_game_t;

/// Initializes an empty map view state.
void mano_map_state_init(mano_map_state_t *view);

/// Releases every buffer and owned array of `view`.
void mano_map_state_destroy(mano_map_state_t *view);

/// Measures the metadata column and canvas boxes for one frame.
mano_map_layout_t mano_map_edit_measure_layout(const mano_frame_t *frame);

/// Begins a reorder or press gesture on the canvas and reports whether a scene
/// card was pressed.
bool mano_map_edit_apply_canvas_input(const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_map_state_t *view,
                                      const mano_map_layout_t *layout,
                                      const mano_canvas_camera_t *camera,
                                      bool has_hovered, size_t hovered);

/// Advances the canvas and modal fades and reports whether input is blocked.
bool mano_map_edit_advance_modals(const mano_game_t *game,
                                  const mano_frame_t *frame,
                                  const mano_map_state_t *view);

/// Handles Escape and the page header navigation.
void mano_map_edit_handle_escape(const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 mano_map_state_t *view,
                                 mano_map_editor_state_t *editor,
                                 bool blocking);

#endif // MANO_GAME_UI_MAP_EDIT_PAGE_H
