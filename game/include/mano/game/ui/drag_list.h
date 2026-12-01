#pragma once

#include <cstddef>
#include <vector>

#include "mano/engine/ui/types.h"

#include "mano/game/ui/state.h"

namespace mano::game::ui {

/** Slot index that stands for no slot in a drag list. */
inline constexpr std::size_t no_slot = static_cast<std::size_t>(-1);

/** Starts dragging the slot `index` that the pointer pressed at (`x`, `y`). */
void drag_list_begin(reorder_list_view &view, std::size_t index, float x,
                     float y, const engine::ui::rect &slot);

/** Whether a slot is being dragged. */
bool drag_list_active(const reorder_list_view &view);

/** Index of the dragged slot. */
std::size_t drag_list_dragged(const reorder_list_view &view);

/** The box the dragged slot follows the pointer in. */
engine::ui::rect drag_list_box(const reorder_list_view &view,
                               const engine::ui::rect &size, float x, float y);

/** Marks `slot` as the place the pointer hovers while dragging; the dragged
    slot itself restores the original order. The data itself only moves when
    the drag ends. */
void drag_list_hover(reorder_list_view &view, std::size_t slot);

/** The slot `index` occupies while the drag hovers `drop`, so the caller can
    slide the other items into their new places before the order commits. */
std::size_t drag_list_slot(const reorder_list_view &view, std::size_t index);

/** Advances the drawn boxes toward the slots the drag assigns, so the items the
    dragged one vacated glide into place; `cells[slot]` is the box of one slot.
    `slots` is left empty while no drag runs. */
void drag_list_animate(reorder_list_view &view, std::size_t count, float delta,
                       const std::vector<engine::ui::rect> &cells);

/** Ends the drag; reports the slot that was clicked when the pointer never
    moved it, or `no_slot` when the drag reordered something. */
std::size_t drag_list_end(reorder_list_view &view);

} // namespace mano::game::ui
