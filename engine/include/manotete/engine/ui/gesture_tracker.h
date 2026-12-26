#ifndef MANOTETE_ENGINE_UI_GESTURE_TRACKER_H
#define MANOTETE_ENGINE_UI_GESTURE_TRACKER_H

#include <cstddef>
#include <cstdint>

#include "manotete/engine/ui/touch_input.h"

namespace manotete::engine::ui::detail {
/// The finger bookkeeping the touch state machine repeats on every event:
/// finding the finger an id names, dropping one while the rest stay in order,
/// and re-deriving the pinch, its anchor and its scale from the two lowest
/// fingers.
struct gesture_tracker {
    /// @param first One finger position.
    /// @param second The other finger position.
    /// @return Straight-line distance between the two, in dp.
    static float distance(point first, point second);

    /// @param value Touch state to search.
    /// @param id Identifier of the event being handled.
    /// @return Index of the finger that holds the id, or the active count when
    /// no active finger holds it.
    static std::size_t find_finger(const touch_detail::state &value,
                                   std::uint64_t id);

    /// Drops the finger at `index` and pulls the ones behind it forward, so the
    /// active fingers stay packed at the front of the array.
    /// @param value Touch state to shrink.
    /// @param index Position of an active finger.
    static void remove_finger(touch_detail::state &value, std::size_t index);

    /// Re-derives the anchor from the two lowest fingers and folds their new
    /// separation into the scale, so the zoom follows the distance those two
    /// fingers travel; a pinch that just began only records its reference.
    /// @param value Touch state to update in place.
    static void update_pinch(touch_detail::state &value);

  private:
    /// @param first One finger position.
    /// @param second The other finger position.
    /// @return The point halfway between the two.
    static point midpoint(point first, point second);
};
} // namespace manotete::engine::ui::detail

#endif // MANOTETE_ENGINE_UI_GESTURE_TRACKER_H
