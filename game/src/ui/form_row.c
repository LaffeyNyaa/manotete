#include "manotete/game/ui/form_row.h"

#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

#define CHECKBOX_SIZE 24.0F

mano_row_boxes_t mano_form_field_row_begin(const mano_frame_t *frame,
                                           const mano_form_field_row_t *spec) {
    const mano_row_boxes_t boxes =
        mano_form_split_row(spec->area, spec->top, spec->share);

    if (spec->label != NULL) {
        mano_screen_field_label(frame, boxes.label, spec->label,
                                spec->label_size, spec->opacity,
                                spec->caption_shift);
    }

    return boxes;
}

bool mano_form_check_row(const mano_frame_t *frame,
                         const mano_form_check_row_t *spec) {
    const mano_row_boxes_t row =
        mano_form_split_row(spec->area, spec->top, spec->share);

    if (spec->label != NULL) {
        mano_screen_field_label(frame, row.label, spec->label, spec->label_size,
                                spec->opacity, spec->caption_shift);
    }

    const mano_rect_t box = {
        .x = row.control.x,
        .y = row.control.y + ((row.control.h - CHECKBOX_SIZE) * 0.5F),
        .w = CHECKBOX_SIZE,
        .h = CHECKBOX_SIZE,
    };

    const mano_rect_t band = {
        .x = row.label.x,
        .y = row.label.y,
        .w = row.label.w + row.control.w,
        .h = row.label.h,
    };

    const bool next = mano_button_widget_checkbox_in(
        mano_frame_buttons(frame), spec->id, box, band, spec->value,
        spec->enabled, spec->opacity);

    return next != spec->value;
}
