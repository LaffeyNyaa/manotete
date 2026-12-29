#ifndef MANO_ENGINE_UI_WIDGET_BASE_H
#define MANO_ENGINE_UI_WIDGET_BASE_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

// The backup's `widget_base` was an abstract base class whose every widget held
// a reference to. C has no inheritance, so the shared animation, press and
// pointer-edit behaviour lives in free functions taking the frame first.

/// Eases a control's hover share toward whether the pointer is over it, at the
/// shared hover speed, so every hoverable surface glides alike.
void mano_widget_approach_hover(mano_frame_t *frame, mano_widget_state_t *state,
                                bool hot);

/// Blends a widget's idle look into its selected or checked look by driving the
/// widget's own glide slot and returning the eased share.
/// @param speed Glide speed in units per second; the backup's default is
/// `MANO_HOVER_SPEED`.
float mano_widget_approach_select(mano_frame_t *frame,
                                  mano_widget_state_t *state, bool selected,
                                  float speed);

/// Applies the hover and press animation of a control; reports whether it
/// consumed the press started this frame. It claims the press before easing it,
/// so a hold starts animating on the frame the pointer went down.
bool mano_widget_pressable(mano_frame_t *frame, mano_widget_id_t id,
                           mano_rect_t box, mano_widget_state_t *state,
                           bool enabled);

/// Gives a text field the focus and the press it just took, leaving the caller
/// to resolve the offset the pointer landed on.
void mano_widget_begin_pointer_edit(mano_frame_t *frame, mano_widget_id_t id,
                                    mano_widget_state_t *state);

/// Ends the pointer edit of `id` on the frame the pointer is released.
void mano_widget_release_pointer_edit(mano_frame_t *frame, mano_widget_id_t id,
                                      mano_widget_state_t *state);

/// Latches a press into a selection drag once the pointer moves away from where
/// it went down.
void mano_widget_update_drag_latch(mano_frame_t *frame, mano_widget_id_t id,
                                   mano_widget_state_t *state, bool active);

/// Advances the shared text caret fade and blink; input or a click restarts it
/// fully visible, while an active selection holds it steady.
float mano_widget_caret_opacity(mano_frame_t *frame, mano_widget_state_t *state,
                                bool focused, bool selecting, bool restart);

/// The caret fade and the selection flag a text field paints with.
mano_caret_paint_t mano_widget_caret_paint_of(mano_frame_t *frame,
                                              mano_widget_state_t *state,
                                              bool focused, bool clicked,
                                              bool typed);

/// @return True while a mouse button or finger is down.
bool mano_widget_pointer_held(const mano_frame_t *frame);

/// @return True when some other widget holds this finger.
bool mano_widget_finger_taken(const mano_frame_t *frame, mano_widget_id_t id);

/// @return True when this frame's key events should restart the caret blink.
bool mano_widget_caret_restart(const mano_frame_t *frame);

#endif // MANO_ENGINE_UI_WIDGET_BASE_H
