#ifndef MANO_ENGINE_UI_TEXT_AREA_SESSION_H
#define MANO_ENGINE_UI_TEXT_AREA_SESSION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

/// The per-frame drawing and input state; owned by the UI context.
typedef struct mano_frame mano_frame_t;

/// One frame's working set of the multi-line editor: the frame, the widget and
/// the buffer it edits, plus the flags the split halves hand to each other, so
/// no half has to re-derive the geometry or rebuild the style. The targets live
/// in the frame's own state, so the session holds pointers.
typedef struct mano_text_area_session {
    mano_frame_t *frame;
    mano_widget_id_t id;
    mano_text_buffer_t *text;
    mano_widget_state_t *state;
    size_t max_length;
    bool enabled;

    mano_rect_t box;
    mano_text_style_t style;
    mano_rect_t content;
    float line;
    float row_step;
    float alpha;

    mano_text_input_result_t result;

    bool hot;
    bool focused;
    bool clicked;
    bool moved;
    bool typed;
    bool recorded;
} mano_text_area_session_t;

#endif // MANO_ENGINE_UI_TEXT_AREA_SESSION_H
