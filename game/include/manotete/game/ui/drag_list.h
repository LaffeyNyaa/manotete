#ifndef MANO_GAME_UI_DRAG_LIST_H
#define MANO_GAME_UI_DRAG_LIST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/card_grid_drawer.h"

/// @return True while a reorder drag is running.
bool mano_drag_list_active(const mano_reorder_list_view_t *view);

/// @return The index of the dragged slot.
size_t mano_drag_list_dragged(const mano_reorder_list_view_t *view);

/// @return The box the dragged slot follows the pointer at `at` in.
mano_rect_t mano_drag_list_box(const mano_reorder_list_view_t *view,
                               mano_rect_t size, mano_point_t at);

/// @return The slot `index` occupies while the drag hovers `drop`.
size_t mano_drag_list_slot(const mano_reorder_list_view_t *view, size_t index);

/// Starts dragging the slot `index` that the pointer pressed at `at`.
void mano_drag_list_begin(const mano_reorder_list_view_t *view, size_t index,
                          mano_point_t at, mano_rect_t slot);

/// Starts a touch drag: the slot centers under the finger instead of keeping
/// the press offset.
void mano_drag_list_begin_touch(const mano_reorder_list_view_t *view,
                                size_t index, mano_rect_t slot);

/// Marks `slot` as the place the pointer hovers while dragging.
void mano_drag_list_hover(const mano_reorder_list_view_t *view, size_t slot);

/// Advances drawn boxes toward their new slots; `cells[slot]` is one slot box.
void mano_drag_list_animate(const mano_reorder_list_view_t *view, float delta,
                            const mano_rect_t *cells, size_t count);

/// Ends the drag; reports the slot that was clicked when nothing moved. A touch
/// drag never reports the original click.
bool mano_drag_list_end(const mano_reorder_list_view_t *view,
                        const size_t *clicked);

#endif // MANO_GAME_UI_DRAG_LIST_H
