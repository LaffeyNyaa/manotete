#ifndef MANO_ENGINE_UI_GESTURE_TRACKER_H
#define MANO_ENGINE_UI_GESTURE_TRACKER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/touch_input_types.h"

/// The pinch a finger set currently describes: the anchor its two lowest
/// fingers straddle, their separation and the scale a caller folds into the
/// running zoom.
typedef struct mano_pinch {
    mano_point_t anchor;
    float separation;
    float scale;
} mano_pinch_t;

/// The finger bookkeeping the touch state machine repeats on every event:
/// finding the finger an id names, dropping one while the rest stay in order,
/// and re-deriving the pinch, its anchor and its scale from the two lowest
/// fingers. Every function here is pure over the set it inspects.
/// @param first One finger position.
/// @param second The other finger position.
/// @return Straight-line distance between the two, in dp.
float mano_gesture_distance(mano_point_t first, mano_point_t second);

/// @param first One finger position.
/// @param second The other finger position.
/// @return The point halfway between the two.
mano_point_t mano_gesture_midpoint(mano_point_t first, mano_point_t second);

/// @param set Fingers to search.
/// @param id Identifier of the finger being handled.
/// @return Index of the finger that holds the id, or `set.count` when no active
/// finger holds it.
size_t mano_gesture_find_finger(const mano_finger_set_t *set, uint64_t id);

/// Drops the finger at `index` and pulls the ones behind it forward, so the
/// active fingers stay packed at the front of the set.
/// @param set Fingers to shrink; an out-of-range index is a no-op.
/// @param index Position of an active finger.
void mano_gesture_remove_finger(mano_finger_set_t *set, size_t index);

/// Re-derives the anchor from the two lowest fingers and folds their new
/// separation into the scale, so the zoom follows the distance those two
/// fingers travel; a pinch that just began only records its reference.
/// @param set Fingers to read.
/// @param previous_separation Separation the last pinch step recorded, or zero
/// when none has run.
/// @return The pinch this set describes; `scale` stays 1 without two fingers.
mano_pinch_t mano_gesture_pinch(const mano_finger_set_t *set,
                                float previous_separation);

#endif // MANO_ENGINE_UI_GESTURE_TRACKER_H
