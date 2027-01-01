#ifndef MANO_GAME_UI_SCENE_ADJACENT_PANEL_H
#define MANO_GAME_UI_SCENE_ADJACENT_PANEL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/scene_adjacent_panel_types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_map_editor_state mano_map_editor_state_t;

typedef struct mano_scene mano_scene_t;

typedef struct mano_scene_state mano_scene_state_t;

/// Vertical gap between two adjacency rows, shared by the panel and the drag
/// slot boxes.
#define MANO_SCENE_ADJACENT_GAP 8.0F

#define MANO_SCENE_ADJACENT_HEIGHT 36.0F

#define MANO_SCENE_ADJACENT_DIALOG_WIDTH 460.0F

#define MANO_SCENE_ADJACENT_DIALOG_ROW_GAP 8.0F

#define MANO_SCENE_ADJACENT_DIALOG_FOOTER_GAP 16.0F

#define MANO_SCENE_ADJACENT_DIALOG_MARGIN 12.0F

/// Adds the scene the dialog picked to the list, saves the map and closes the
/// dialog.
void mano_scene_adjacent_confirm_dialog(const mano_game_t *game,
                                        mano_scene_state_t *view);

/// Writes the reordered list back, drops a neighbour the row removed and saves
/// the map once.
void mano_scene_adjacent_commit_changes(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_scene_state_t *view,
                                        const mano_map_t *map_data,
                                        const mano_scene_t *item,
                                        bool has_removed, size_t removed_index);

/// Draws the row's name face and its delete button.
void mano_scene_adjacent_draw_faces(const mano_frame_t *frame,
                                    mano_rect_t name_box, const char *name,
                                    size_t name_size, mano_rect_t remove_box,
                                    const mano_scene_adjacent_face_t *face);

/// Draws one adjacency row and reports what the pointer did on it.
mano_scene_adjacent_row_result_t
mano_scene_adjacent_draw_row(const mano_frame_t *frame, mano_rect_t row_box,
                             const char *name, size_t name_size, size_t index,
                             const mano_scene_adjacent_row_widths_t *widths);

/// @return The height the empty-list hint needs at `width`.
float mano_scene_adjacent_empty_rows_height(const mano_frame_t *frame,
                                            float width);

/// Follows the dragged row into whichever slot the pointer is over.
void mano_scene_adjacent_hover_drag_slot(const mano_scene_state_t *view,
                                         const mano_frame_t *frame,
                                         const mano_rect_t *cells,
                                         size_t cell_count);

/// Measures the header row, the add button and the row extents below `top`.
mano_scene_adjacent_panel_layout_t
mano_scene_adjacent_measure_panel(const mano_frame_t *frame, mano_rect_t area,
                                  float top);

/// Draws the add button and the button that opens its dialog.
void mano_scene_adjacent_draw_add_controls(
    const mano_frame_t *frame, mano_map_editor_state_t *editor,
    mano_scene_state_t *view, const mano_map_t *map_data,
    const mano_scene_adjacent_panel_layout_t *layout);

/// Draws the scrolling neighbour rows, reporting the removed index if any.
bool mano_scene_adjacent_draw_rows(
    const mano_frame_t *frame, const mano_scene_state_t *view,
    const mano_map_t *map_data, const mano_scene_t *item, mano_rect_t area,
    const mano_scene_adjacent_panel_layout_t *layout, size_t *removed_index);

/// Draws the hint shown while the scene has no neighbours.
void mano_scene_adjacent_draw_empty(const mano_frame_t *frame, mano_rect_t area,
                                    float rows_top);

/// Draws the row being dragged last so it floats above the remaining rows.
void mano_scene_adjacent_draw_held_row(
    const mano_frame_t *frame, const mano_scene_state_t *view,
    const mano_map_t *map_data, const mano_scene_t *item, mano_rect_t area,
    const mano_scene_adjacent_panel_layout_t *layout);

#endif // MANO_GAME_UI_SCENE_ADJACENT_PANEL_H
