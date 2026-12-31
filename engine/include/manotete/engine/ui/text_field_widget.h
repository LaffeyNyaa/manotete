#ifndef MANO_ENGINE_UI_TEXT_FIELD_WIDGET_H
#define MANO_ENGINE_UI_TEXT_FIELD_WIDGET_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Single-line text editing, caret blink and the shared text-field frame. The
/// handle is opaque and belongs to the frame that owns it.
typedef struct mano_text_field_widget mano_text_field_widget_t;

/// The per-frame input and painting state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the text field widget bound to `frame` and `painter`, which must
/// outlive it.
/// @return The new widget, or NULL when it cannot be allocated.
mano_text_field_widget_t *
mano_text_field_widget_create(mano_frame_t *frame,
                              mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_text_field_widget_destroy(mano_text_field_widget_t *widget);

/// Draws a single-line text field and edits the text in place; with `password`
/// set it paints bullets instead of the glyphs it holds, `opacity` fades the
/// field with the panel around it, and `charset` filters the characters typed
/// or pasted into it. The caller keeps ownership of the `malloc`ed,
/// NUL-terminated block `text` points at; the field grows it with `realloc`
/// when a typed character needs room and leaves it untouched when a growth
/// fails.
/// @param id Stable widget id of this field for the life of its screen.
/// @param box Box the field fills.
/// @param text Caller-owned text block and its size and capacity, kept
/// NUL-terminated after every edit.
/// @param max_length Longest text accepted in bytes, or zero for no limit.
/// @param password True to mask the text with bullets.
/// @param opacity Fades the field with the panel around it.
/// @param charset Characters new input may insert.
/// @return What the field consumed this frame.
mano_text_input_result_t mano_text_field_widget_text_input(
    mano_text_field_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool password, float opacity,
    mano_text_charset_t charset);

/// Same as `mano_text_field_widget_text_input`, painting the text and its
/// input composition in `tint` instead of the theme body color, so a field
/// shows the chosen theme color directly instead of overpainting it. Focus,
/// scrolling, selection and the caret stay identical; the caret, selection
/// highlight and border keep their theme colors.
/// @param tint Text color before `opacity` scales it.
mano_text_input_result_t mano_text_field_widget_text_input_tinted(
    mano_text_field_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool password, float opacity,
    mano_text_charset_t charset, mano_color_t tint);

/// Paints a text field's frame: the focus animation, the filled box and the
/// stroke; `enabled` selects the disabled border and `alpha` fades the field
/// with the panel around it.
void mano_text_field_widget_frame(mano_text_field_widget_t *widget,
                                  mano_rect_t box, mano_widget_state_t *state,
                                  bool focused, bool enabled, float alpha);

/// Publishes the focused field's box and caret, so the interface lifts the
/// caret clear of the on-screen keyboard.
void mano_text_field_widget_publish_focus(mano_text_field_widget_t *widget,
                                          mano_widget_id_t id, mano_rect_t box,
                                          mano_rect_t caret_box);

#endif // MANO_ENGINE_UI_TEXT_FIELD_WIDGET_H
