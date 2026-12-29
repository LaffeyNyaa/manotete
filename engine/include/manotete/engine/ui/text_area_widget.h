#ifndef MANO_ENGINE_UI_TEXT_AREA_WIDGET_H
#define MANO_ENGINE_UI_TEXT_AREA_WIDGET_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// Multi-line text editor that wraps text into a box and edits it in place.
/// The handle is opaque and belongs to the frame that owns it.
typedef struct mano_text_area_widget mano_text_area_widget_t;

/// The per-frame drawing and input state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// The shared drawing primitives of a frame; owned by the frame.
typedef struct mano_surface_painter mano_surface_painter_t;

/// Creates the text area widget bound to `frame` and `painter`, which must
/// outlive it.
/// @return The new widget, or NULL when it cannot be allocated.
mano_text_area_widget_t *
mano_text_area_widget_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter);

/// Releases `widget`; NULL is a no-op.
void mano_text_area_widget_destroy(mano_text_area_widget_t *widget);

/// Draws a multi-line text field that wraps the text into `box` and edits it in
/// place. Enter starts a new line, Ctrl+Z/Y undo and redo, and a double click
/// selects the word under the pointer. While focused and its text overflows,
/// the area keeps the wheel and the one-finger pan over its box for itself and
/// an enclosing scroll region defers both to it.
/// @param id Stable widget id of this area for the life of its screen.
/// @param box Box the area fills.
/// @param text Caller-owned text block and its size and capacity, kept
/// NUL-terminated after every edit.
/// @param max_length Longest text accepted in bytes, or zero for no limit.
/// @param enabled Whether the area takes input.
/// @param opacity Fades the area with the panel around it.
/// @return What the area consumed this frame.
mano_text_input_result_t mano_text_area_widget_text_area(
    mano_text_area_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool enabled, float opacity);

#endif // MANO_ENGINE_UI_TEXT_AREA_WIDGET_H
