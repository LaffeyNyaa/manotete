#ifndef MANO_ENGINE_UI_FOCUS_STATE_H
#define MANO_ENGINE_UI_FOCUS_STATE_H

#include <stdbool.h>

#include "manotete/engine/ui/focus_state_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// Per-frame interaction gates, widget focus and on-screen keyboard anchor. The
/// handle is opaque; `mano_frame_t` owns it.
typedef struct mano_focus_state mano_focus_state_t;

/// @return A focus state with interaction open, no blocked gate and no owner,
/// or NULL when it cannot be allocated.
mano_focus_state_t *mano_focus_state_create(void);

/// Releases `state`; NULL is a no-op.
void mano_focus_state_destroy(mano_focus_state_t *state);

/// Replaces the three gates at once, as the frame start does.
void mano_focus_state_set(mano_focus_state_t *state, mano_focus_flags_t values);

/// Opens or closes the pointer-input gate; controls drawn while false still
/// paint but take no pointer input.
void mano_focus_state_set_interactive(mano_focus_state_t *state, bool value);

/// Raises or clears the transition gate that keeps every control from reacting.
void mano_focus_state_set_blocked(mano_focus_state_t *state, bool value);

/// Records which widget owns the press started this frame.
void mano_focus_state_set_pressed_id(mano_focus_state_t *state,
                                     mano_widget_id_t value);

/// Moves the keyboard focus to `value`.
void mano_focus_state_set_focus_id(mano_focus_state_t *state,
                                   mano_widget_id_t value);

/// Notes that this frame's press landed on the focused field, so the focus
/// survives the end-of-frame sweep.
void mano_focus_state_set_focus_clicked(mano_focus_state_t *state, bool value);

/// Records the widget that captured the finger.
void mano_focus_state_set_touch_capture(mano_focus_state_t *state,
                                        mano_widget_id_t value);

/// Publishes the text field that owns the platform text input this frame.
void mano_focus_state_set_text_focus(mano_focus_state_t *state,
                                     mano_text_focus_t value);

/// Stops platform text input until another field claims it.
void mano_focus_state_clear_text_focus(mano_focus_state_t *state);

/// Sweeps the press and focus ids after a frame's popups have run: a release
/// clears the press id, and a press that did not click a field clears the focus
/// id.
/// @param released Whether the left button or finger came up this frame.
/// @param pressed Whether the left button or finger went down this frame.
void mano_focus_state_sweep_end(mano_focus_state_t *state, bool released,
                                bool pressed);

/// @return The three gates.
mano_focus_flags_t mano_focus_state_flags(const mano_focus_state_t *state);

/// @return The three owner ids.
mano_focus_ids_t mano_focus_state_ids(const mano_focus_state_t *state);

/// @return The text field that owns platform text input.
mano_text_focus_t
mano_focus_state_focused_text(const mano_focus_state_t *state);

/// @return Whether controls drawn under this frame take pointer input.
bool mano_focus_state_interactive(const mano_focus_state_t *state);

/// @return Whether a transition keeps every control from reacting.
bool mano_focus_state_blocked(const mano_focus_state_t *state);

/// @return Whether this frame's press landed on the focused field.
bool mano_focus_state_focus_clicked(const mano_focus_state_t *state);

/// @return The widget owning the press, or zero.
mano_widget_id_t mano_focus_state_pressed_id(const mano_focus_state_t *state);

/// @return The focused widget, or zero.
mano_widget_id_t mano_focus_state_focus_id(const mano_focus_state_t *state);

/// @return The widget that captured the finger, or zero.
mano_widget_id_t
mano_focus_state_touch_capture(const mano_focus_state_t *state);

/// @return Id of the field owning platform text input, or zero.
mano_widget_id_t
mano_focus_state_text_focus_id(const mano_focus_state_t *state);

/// @return Box of the field owning platform text input, in dp.
mano_rect_t mano_focus_state_text_focus_box(const mano_focus_state_t *state);

/// @return Caret offset of the focused field, in dp from its text start.
float mano_focus_state_text_focus_cursor(const mano_focus_state_t *state);

/// @return Caret rectangle of the focused field, in dp.
mano_rect_t mano_focus_state_text_focus_caret(const mano_focus_state_t *state);

#endif // MANO_ENGINE_UI_FOCUS_STATE_H
