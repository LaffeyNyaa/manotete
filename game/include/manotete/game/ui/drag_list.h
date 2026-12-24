#ifndef MANOTETE_GAME_UI_DRAG_LIST_H
#define MANOTETE_GAME_UI_DRAG_LIST_H

#include <cstddef>
#include <optional>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
bool drag_list_active(const reorder_list_view &view);

std::size_t drag_list_dragged(const reorder_list_view &view);

/// The box the dragged slot follows the pointer at `at` in.
engine::ui::rect drag_list_box(const reorder_list_view &view,
                               const engine::ui::rect &size,
                               const engine::ui::point &at);

/// The slot `index` occupies while the drag hovers `drop`, so the caller can
/// slide the other items into their new places before the order commits.
std::size_t drag_list_slot(const reorder_list_view &view, std::size_t index);

struct drag_list_helpers {
    /// Starts dragging the slot `index` that the pointer pressed at `at`.
    static void drag_list_begin(reorder_list_view &view, std::size_t index,
                                const engine::ui::point &at,
                                const engine::ui::rect &slot);

    /// Starts a touch drag: the slot centres under the finger instead of
    /// keeping the press offset, so the held item snaps to the touch point.
    static void drag_list_begin_touch(reorder_list_view &view,
                                      std::size_t index,
                                      const engine::ui::rect &slot);

    /// Marks `slot` as the place the pointer hovers while dragging; the dragged
    /// slot itself restores the original order. The data itself only moves when
    /// the drag ends.
    static void drag_list_hover(reorder_list_view &view, std::size_t slot);

    /// Advances the drawn boxes toward the slots the drag assigns, so the items
    /// the dragged one vacated glide into place; `cells[slot]` is the box of
    /// one slot. `slots` is left empty while no drag runs.
    static void drag_list_animate(reorder_list_view &view, float delta,
                                  const std::vector<engine::ui::rect> &cells,
                                  std::size_t count);

    /// Ends the drag; reports the slot that was clicked when the pointer never
    /// moved it, and nothing when the drag reordered something. A touch drag
    /// never reports the original click.
    static std::optional<std::size_t> drag_list_end(reorder_list_view &view);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_DRAG_LIST_H
