#ifndef MANO_ENGINE_UI_TOUCH_INPUT_H
#define MANO_ENGINE_UI_TOUCH_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/touch_input_types.h"
#include "manotete/engine/ui/widget_common.h"

/// How many fingers the state tracks at once; a sixth is ignored rather than
/// reusing a slot one of the others still holds.
#define MANO_MAXIMUM_FINGERS 5U

/// How far a finger must travel, in dp, before it becomes a pan instead of a
/// tap.
#define MANO_TOUCH_DRAG_THRESHOLD 8.0F

/// How long an unmoving finger has to stay down, in milliseconds, before it
/// becomes a long press.
#define MANO_LONG_PRESS_MS 500U

/// Per-frame touch gesture state. The handle is opaque; `mano_
/// context` owns it and feeds it every finger event.
typedef struct mano_touch_state mano_touch_state_t;

/// @return An empty touch state with no finger down, or NULL when it cannot be
/// allocated.
mano_touch_state_t *mano_touch_state_create(void);

/// Releases `state`; NULL is a no-op.
void mano_touch_state_destroy(mano_touch_state_t *state);

/// Publishes this frame's gesture and ages the one-finger long press.
/// @param state Touch state to advance.
/// @param now_ms Current time in milliseconds.
/// @param output Receives the gestures this frame recognizes.
void mano_touch_state_begin_frame(mano_touch_state_t *state, uint64_t now_ms,
                                  mano_touch_gesture_t *output);

/// Records a finger going down at `position`, which is already in dp.
/// @param id The platform's stable finger id.
/// @param position Where the finger touched, in dp.
/// @param now_ms Current time in milliseconds.
void mano_touch_state_down(mano_touch_state_t *state, uint64_t id,
                           mano_point_t position, uint64_t now_ms);

/// Records a finger moving; the first move past the drag threshold turns the
/// gesture into a pan, and a second finger turns it into a pinch.
void mano_touch_state_move(mano_touch_state_t *state, uint64_t id,
                           mano_point_t position);

/// Records a finger lifting; the last one up decides whether a tap is still
/// pending for the synthetic click.
void mano_touch_state_up(mano_touch_state_t *state, uint64_t id);

/// Drops every finger, suppressing the click and reporting the release.
void mano_touch_state_cancel(mano_touch_state_t *state);

/// @return How many fingers are down.
size_t mano_touch_state_count(const mano_touch_state_t *state);

/// @return The finger at `index`, or a zeroed finger when it is out of range.
mano_finger_t mano_touch_state_finger_at(const mano_touch_state_t *state,
                                         size_t index);

/// @return True while a touch sequence holds the pan and pinch bookkeeping.
bool mano_touch_state_panning(const mano_touch_state_t *state);

/// @return True while two fingers drive a pinch.
bool mano_touch_state_pinching(const mano_touch_state_t *state);

#endif // MANO_ENGINE_UI_TOUCH_INPUT_H
