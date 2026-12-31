#ifndef MANO_ENGINE_UI_BUTTON_WIDGET_H
#define MANO_ENGINE_UI_BUTTON_WIDGET_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/button_widget_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Buttons, checkboxes and sliders share one press animation and one face
/// colour ladder. The handle is opaque and belongs to the frame that owns it.
typedef struct mano_button_widget mano_button_widget_t;

/// The per-frame input and painting state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the button widget bound to `frame` and `painter`, which must outlive
/// it.
/// @param frame Frame whose widget states and input it reads and writes.
/// @param painter Shared drawing primitives it paints with.
/// @return The new widget, or NULL when it cannot be allocated.
mano_button_widget_t *
mano_button_widget_create(mano_frame_t *frame, mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_button_widget_destroy(mano_button_widget_t *widget);

/// Draws a button and reports whether the player activated it this frame.
/// @param widget Widget painting the button.
/// @param id Stable widget id of this button for the life of its screen.
/// @param box Box the button fills.
/// @param label Label text, centered in the box; a NULL `label` draws none.
/// @param label_size Byte length of `label`.
/// @param style Look of the button; NULL selects the neutral default.
/// @return True on the frame the press completes inside `box`.
bool mano_button_widget_button(mano_button_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t box,
                               const char *label, size_t label_size,
                               const mano_button_style_t *style);

/// Draws a checkbox square and returns the value it settles on, toggling when
/// the player presses it.
/// @param checked Current value; the press flips it.
/// @param enabled False paints it dimmed and stops its hover and press.
/// @param opacity Opacity of the whole checkbox, clamped to [0, 1].
/// @return The checkbox value after this frame's input.
bool mano_button_widget_checkbox(mano_button_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 bool checked, bool enabled, float opacity);

/// Draws a checkbox square that reacts to `hit_box` while painting only
/// `box`: hovering or pressing anywhere in `hit_box` drives the square's
/// hover and press animation and toggles it, so a row can make its whole band
/// the click target without lighting up the row itself.
/// @param box Painted square.
/// @param hit_box Region whose hover and press drive the square; pass `box`
/// for a square that reacts only over itself.
/// @return The checkbox value after this frame's input.
bool mano_button_widget_checkbox_in(mano_button_widget_t *widget,
                                    mano_widget_id_t id, mano_rect_t box,
                                    mano_rect_t hit_box, bool checked,
                                    bool enabled, float opacity);

/// Draws a slider over the given value and writes the dragged value back.
/// @param value Slider value before input, and the dragged value after.
/// @param range Value range the thumb maps onto.
/// @return True when the drag moved `value` this frame.
bool mano_button_widget_slider(mano_button_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t box,
                               float *value, mano_slider_range_t range);

#endif // MANO_ENGINE_UI_BUTTON_WIDGET_H
