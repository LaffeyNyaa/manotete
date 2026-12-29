#ifndef MANO_ENGINE_UI_POINTER_INPUT_H
#define MANO_ENGINE_UI_POINTER_INPUT_H

#include <stdbool.h>

#include "manotete/engine/ui/pointer_input_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/widget_common.h"

/// Per-frame pointer, wheel and touch input, plus the scrolling areas claimed
/// by popups and focused text editors. The handle is opaque and owned by
/// `mano_frame_t`.
typedef struct mano_pointer_input mano_pointer_input_t;

/// @return An input object with everything released, or NULL when it cannot be
/// allocated.
mano_pointer_input_t *mano_pointer_input_create(void);

/// Releases `input`; NULL is a no-op.
void mano_pointer_input_destroy(mano_pointer_input_t *input);

/// Replaces everything the pointer and touch contribute this frame.
void mano_pointer_input_set(mano_pointer_input_t *input,
                            mano_pointer_values_t values);

void mano_pointer_input_set_mouse(mano_pointer_input_t *input,
                                  mano_point_t value);

void mano_pointer_input_set_buttons(mano_pointer_input_t *input,
                                    mano_mouse_flags_t value);

void mano_pointer_input_set_wheel(mano_pointer_input_t *input,
                                  mano_wheel_state_t value);

void mano_pointer_input_set_wheel_used(mano_pointer_input_t *input, bool value);

void mano_pointer_input_set_touch(mano_pointer_input_t *input,
                                  mano_touch_gesture_t value);

/// Records the box of an open popup panel, which claims the wheel for itself
/// over that box so the screen underneath never scrolls twice.
void mano_pointer_input_set_popup_wheel_area(mano_pointer_input_t *input,
                                             mano_rect_t value);

/// Records the box of the focused text editor, which claims the wheel and the
/// one-finger pan over that box for itself.
void mano_pointer_input_set_text_scroll_area(mano_pointer_input_t *input,
                                             mano_rect_t value);

/// Drops both claimed areas, which the context does at the end of every frame
/// so a closed popup or blurred editor never holds the wheel into the next.
void mano_pointer_input_clear_areas(mano_pointer_input_t *input);

/// Suppresses the one-finger pan for this frame while a drag owns the finger,
/// so an enclosing scroll region does not pan underneath it.
void mano_pointer_input_clear_pan(mano_pointer_input_t *input);

/// @return The pointer position in dp.
mano_point_t mano_pointer_input_mouse(const mano_pointer_input_t *input);

/// @return This frame's button transitions.
mano_mouse_flags_t
mano_pointer_input_buttons(const mano_pointer_input_t *input);

/// @return This frame's wheel motion and whether it was claimed.
mano_wheel_state_t mano_pointer_input_wheel(const mano_pointer_input_t *input);

/// @return This frame's touch gestures.
mano_touch_gesture_t
mano_pointer_input_touch(const mano_pointer_input_t *input);

/// @return The box an open popup panel claims the wheel over, or an empty box.
mano_rect_t
mano_pointer_input_popup_wheel_area(const mano_pointer_input_t *input);

/// @return The box the focused text editor claims the wheel over, or an empty
/// box.
mano_rect_t
mano_pointer_input_text_scroll_area(const mano_pointer_input_t *input);

#endif // MANO_ENGINE_UI_POINTER_INPUT_H
