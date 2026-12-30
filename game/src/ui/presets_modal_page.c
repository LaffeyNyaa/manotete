#include "manotete/game/ui/presets_modal_page.h"

#include <math.h>
#include <stddef.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/screen.h"

#define DIALOG_CONTENT_TOP 52.0F
#define DIALOG_PADDING 16.0F
#define FIELD_GAP 6.0F
#define CAPTION_GAP 14.0F
#define VOICE_GAP 14.0F
#define MESSAGE_GAP 10.0F

void mano_presets_modal_page_clamp_index(const mano_preset_list_t *presets,
                                         size_t *selected_index) {
    if (selected_index == NULL) {
        return;
    }

    const size_t count = presets != NULL ? presets->count : 0;

    if (count == 0) {
        *selected_index = 0;
    } else if (*selected_index >= count) {
        *selected_index = count - 1;
    }
}

mano_presets_modal_metrics_t
mano_presets_modal_page_measure_modal(mano_frame_t *frame, float ceiling) {
    const mano_text_style_t body_style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const float line = mano_text_engine_line_height(engine, &body_style);

    mano_text_style_t wrap_style = body_style;
    wrap_style.wrap = true;

    const float wrapped_line =
        mano_text_engine_line_height(engine, &wrap_style);

    const float wrap_gap = fmaxf(0.0F, wrap_style.line_gap);

    const float default_speech =
        (2.0F * MANO_TEXT_BOX_PADDING_Y) +
        ((float)MANO_PRESETS_SPEECH_LINES * wrapped_line) +
        ((float)(MANO_PRESETS_SPEECH_LINES - 1U) * wrap_gap);

    const float min_speech =
        (2.0F * MANO_TEXT_BOX_PADDING_Y) +
        ((float)MANO_PRESETS_SPEECH_MIN_LINES * wrapped_line) +
        ((float)(MANO_PRESETS_SPEECH_MIN_LINES - 1U) * wrap_gap);

    const float fixed_body = MANO_ROW_HEIGHT + CAPTION_GAP + line + FIELD_GAP +
                             VOICE_GAP + MANO_ROW_HEIGHT;

    float wanted = DIALOG_CONTENT_TOP + MANO_PRESETS_BODY_GAP + fixed_body +
                   default_speech + MESSAGE_GAP + line + MESSAGE_GAP +
                   MANO_THEME_MODAL_FOOTER_HEIGHT + DIALOG_PADDING +
                   MANO_THEME_STROKE;

    if (wanted > ceiling) {
        wanted -= fminf(wanted - ceiling, default_speech - min_speech);
    }

    const mano_presets_modal_metrics_t metrics = {
        line,
        fminf(wanted, ceiling),
        fixed_body,
    };

    return metrics;
}

void mano_presets_modal_page_draw_body(
    mano_frame_t *frame, const mano_preset_list_t *presets,
    size_t *selected_index, mano_rect_t content, float body_top,
    float body_bottom, float alpha, bool ready, bool detail_room,
    const mano_presets_modal_callbacks_t *callbacks) {
    const float list_width = content.w * MANO_PRESETS_LIST_SHARE;

    const mano_rect_t list_area = {
        content.x,
        body_top,
        list_width,
        fmaxf(0.0F, body_bottom - body_top),
    };

    const mano_rect_t pane = {
        content.x + list_width + MANO_PRESETS_COLUMN_GAP,
        body_top,
        fmaxf(0.0F, content.w - list_width - MANO_PRESETS_COLUMN_GAP),
        fmaxf(0.0F, body_bottom - body_top),
    };

    if (callbacks != NULL && callbacks->draw_names != NULL) {
        callbacks->draw_names(callbacks->user, frame, presets, selected_index,
                              list_area, body_bottom, ready, alpha);
    }

    mano_presets_modal_page_clamp_index(presets, selected_index);

    if (callbacks != NULL && callbacks->sync_preview != NULL) {
        callbacks->sync_preview(callbacks->user, *selected_index, ready);
    }

    if (presets != NULL && presets->count > 0 && pane.w > 0.0F && detail_room &&
        callbacks != NULL && callbacks->draw_detail != NULL) {
        callbacks->draw_detail(callbacks->user, frame, presets, *selected_index,
                               pane, body_bottom, ready, alpha);
    }
}

mano_presets_modal_action_t
mano_presets_modal_page_draw_footer(mano_frame_t *frame, const char *message,
                                    size_t message_size, mano_rect_t content,
                                    const mano_preset_footer_place_t *place,
                                    float alpha, bool ready) {
    if (message != NULL && message_size > 0) {
        const mano_text_style_t style = mano_make_text_style(
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_error, alpha),
            MANO_TEXT_ALIGN_LEFT, place->line, MANO_FONT_FACE_BODY);

        mano_surface_painter_draw_text(mano_frame_surfaces(frame),
                                       (mano_rect_t){content.x,
                                                     place->message_top,
                                                     content.w, place->line},
                                       message, message_size, &style);
    }

    const char *confirm_label =
        mano_locale_tr(mano_locale_instance(), "commonConfirm", 13);

    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const float gap = 12.0F;
    const float width = (content.w - gap) * 0.5F;

    const mano_rect_t confirm_box = {content.x, place->top, width,
                                     MANO_THEME_MODAL_FOOTER_HEIGHT};

    const mano_rect_t cancel_box = {content.x + width + gap, place->top, width,
                                    MANO_THEME_MODAL_FOOTER_HEIGHT};

    const mano_button_style_t confirm_style = {
        true, false, false, 0, MANO_TEXT_ALIGN_CENTER, alpha, 1.0F,
    };

    const mano_button_style_t cancel_style = {
        false, false, false, 0, MANO_TEXT_ALIGN_CENTER, alpha, 1.0F,
    };

    mano_button_widget_t *buttons = mano_frame_buttons(frame);

    const bool confirmed =
        ready &&
        mano_button_widget_button(
            buttons, mano_widget_key("presets-dialog-confirm", 22), confirm_box,
            confirm_label, confirm_label != NULL ? strlen(confirm_label) : 0,
            &confirm_style);

    const bool canceled =
        ready &&
        mano_button_widget_button(
            buttons, mano_widget_key("presets-dialog-cancel", 21), cancel_box,
            cancel_label, cancel_label != NULL ? strlen(cancel_label) : 0,
            &cancel_style);

    if (confirmed) {
        return MANO_PRESETS_MODAL_ACTION_CONFIRM;
    }

    return canceled ? MANO_PRESETS_MODAL_ACTION_CANCEL
                    : MANO_PRESETS_MODAL_ACTION_NONE;
}
