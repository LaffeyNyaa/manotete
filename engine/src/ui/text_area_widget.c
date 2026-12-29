#include "manotete/engine/ui/text_area_widget.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_editor.h"
#include "manotete/engine/ui/text_area_session.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_text_area_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
    mano_text_area_editor_t *editor;
    mano_text_area_session_t configured;
};

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

mano_text_area_widget_t *
mano_text_area_widget_create(mano_frame_t *frame,
                             mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_text_area_widget_t *widget =
        (mano_text_area_widget_t *)calloc(1U, sizeof(mano_text_area_widget_t));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    widget->editor = mano_text_area_editor_create(
        frame, painter, mano_frame_text_fields(frame));

    if (widget->editor == NULL) {
        mano_text_area_widget_destroy(widget);
        return NULL;
    }

    return widget;
}

void mano_text_area_widget_destroy(mano_text_area_widget_t *widget) {
    if (widget == NULL) {
        return;
    }

    mano_text_area_editor_destroy(widget->editor);
    free(widget);
}

mano_text_input_result_t mano_text_area_widget_text_area(
    mano_text_area_widget_t *widget, mano_widget_id_t id, mano_rect_t box,
    mano_text_buffer_t *text, size_t max_length, bool enabled, float opacity) {
    mano_text_input_result_t empty = {false, false, false};

    if (widget == NULL || text == NULL) {
        return empty;
    }

    if (text->data == NULL ? text->size != 0U : text->size >= text->capacity) {
        return empty;
    }

    mano_text_area_session_t *session = &widget->configured;

    session->frame = widget->frame;
    session->id = id;
    session->text = text;
    session->state = mano_frame_state(widget->frame, id);
    session->max_length = max_length;
    session->enabled = enabled;
    session->box = box;

    session->style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    session->style.wrap = true;
    session->alpha = clamp_unit(opacity);
    session->clicked = false;
    session->moved = false;
    session->typed = false;
    session->recorded = false;
    session->result = empty;

    mano_text_area_editor_bind(widget->editor, session);
    return mano_text_area_editor_run(widget->editor);
}
