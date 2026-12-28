#ifndef MANOTETE_GAME_UI_SCENE_ADJACENT_DRAG_SLOTS_H
#define MANOTETE_GAME_UI_SCENE_ADJACENT_DRAG_SLOTS_H

#include <cstddef>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The slot rectangles a reordering drag paints for adjacent-scene rows,
/// empty while no drag runs.
/// @param drag Reorder state read only to test whether a drag is active.
/// @param area Screen rectangle in logical pixels.
/// @param rows_top Top edge of the first row in logical pixels.
/// @param adjacent_count Number of rows to lay out.
/// @return One box per slot in logical pixels, or an empty vector.
/// @throws std::bad_alloc when allocating the boxes.
std::vector<engine::ui::rect>
scene_adjacent_drag_slot_boxes(const reorder_list_view &drag,
                               const engine::ui::rect &area, float rows_top,
                               std::size_t adjacent_count);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_ADJACENT_DRAG_SLOTS_H
