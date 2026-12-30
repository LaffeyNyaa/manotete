#include "manotete/game/ui/character_edit_terms_modal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/character_edit_terms.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

#define TERM_ROW_GAP 8.0F
#define SIDE_BUTTON_EXTRA 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

mano_terms_layout_t mano_character_edit_terms_modal_measure(mano_frame_t *frame,
                                                            size_t count) {
    mano_terms_layout_t metrics = {0};
    metrics.empty = count == 0U;
    metrics.has_notice = metrics.empty || count >= MANO_TERM_CAPACITY;

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    metrics.line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    metrics.notice_height =
        metrics.has_notice ? TERM_ROW_GAP + metrics.line : 0.0F;

    metrics.header_row_height = MANO_ROW_HEIGHT;
    metrics.row_pitch = TERM_ROW_GAP + MANO_ROW_HEIGHT;
    metrics.rows_height = (float)count * metrics.row_pitch;

    const float fixed_body = metrics.header_row_height + metrics.notice_height +
                             MANO_CHARACTER_MESSAGE_GAP +
                             MANO_THEME_MODAL_FOOTER_HEIGHT;

    const mano_modal_layout_input_t input = {
        .viewport_height =
            (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame)),
        .margin = MANO_SCREEN_PAGE_PADDING_Y,
        .dialog_overhead = MANO_FORM_DIALOG_CONTENT_TOP +
                           MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE,
        .fixed_body = fixed_body,
        .rows_height = metrics.rows_height,
        .header_height = metrics.header_row_height,
        .footer_gap = metrics.notice_height + MANO_CHARACTER_MESSAGE_GAP,
    };

    metrics.list = mano_modal_list_layout(input);

    const mano_button_metrics_t button_metrics = {
        MANO_THEME_BODY_SIZE,
        14.0F,
        MANO_ROW_HEIGHT,
    };

    const char *add = TR("commonAdd");
    const char *del = TR("commonDelete");

    metrics.add_width =
        mano_screen_button_width(frame, add, add != NULL ? strlen(add) : 0U,
                                 button_metrics) +
        SIDE_BUTTON_EXTRA;

    metrics.delete_width =
        mano_screen_button_width(frame, del, del != NULL ? strlen(del) : 0U,
                                 button_metrics) +
        SIDE_BUTTON_EXTRA;

    return metrics;
}

void mano_character_edit_terms_modal_draw_header(
    mano_frame_t *frame, mano_rect_t content,
    const mano_terms_layout_t *metrics, float alpha, bool at_capacity,
    mano_character_t *entry) {
    const mano_rect_t list_box = {
        content.x,
        content.y + metrics->list.list_y,
        content.w,
        metrics->list.list_height,
    };

    const float row_width =
        mano_scroll_content_width(list_box, metrics->rows_height);

    const float input_width =
        (row_width - metrics->delete_width - (MANO_CHARACTER_BODY_GAP * 2.0F)) *
        0.5F;

    const char *add = TR("commonAdd");

    const mano_button_style_t add_style = {
        false, false, at_capacity, 0, MANO_TEXT_ALIGN_CENTER, alpha, 1.0F,
    };

    const mano_rect_t add_box = {mano_rect_right(content) - metrics->add_width,
                                 content.y, metrics->add_width,
                                 metrics->header_row_height};

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("terms-add", 9U),
            add_box, add, add != NULL ? strlen(add) : 0U, &add_style)) {
        (void)mano_character_term_add(entry);
    }

    const char *source = TR("termsSource");
    const char *target = TR("termsTarget");

    mano_screen_label(frame,
                      (mano_rect_t){content.x, content.y, input_width,
                                    metrics->header_row_height},
                      source, source != NULL ? strlen(source) : 0U,
                      MANO_THEME_SMALL_SIZE,
                      mano_color_scaled_alpha(mano_theme_secondary, alpha),
                      MANO_TEXT_ALIGN_LEFT);

    mano_screen_label(
        frame,
        (mano_rect_t){content.x + input_width + MANO_CHARACTER_BODY_GAP,
                      content.y, input_width, metrics->header_row_height},
        target, target != NULL ? strlen(target) : 0U, MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT);
}

void mano_character_edit_terms_modal_draw_rows(
    mano_frame_t *frame, mano_game_t *game, mano_character_t *entry,
    mano_rect_t list_box, const mano_terms_layout_t *metrics, float alpha) {
    const size_t count = mano_character_term_count(entry);
    const mano_widget_id_t scroll_id = mano_widget_key("terms-scroll", 12U);

    if (metrics->rows_height > metrics->list.list_height &&
        !mano_game_character_editor(game)->terms_modal_open) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame), scroll_id);
    }

    float offset = 0.0F;

    if (count > 0U) {
        offset = mano_scroll_widget_area(mano_frame_scrolling(frame), scroll_id,
                                         list_box, metrics->rows_height);
    }

    const float row_width =
        mano_scroll_content_width(list_box, metrics->rows_height);

    const float input_width =
        (row_width - metrics->delete_width - (MANO_CHARACTER_BODY_GAP * 2.0F)) *
        0.5F;

    for (size_t index = 0U; index < count; ++index) {
        const mano_rect_t row = {
            list_box.x,
            list_box.y + TERM_ROW_GAP + ((float)index * metrics->row_pitch) -
                offset,
            row_width,
            MANO_ROW_HEIGHT,
        };

        const mano_term_row_metrics_t row_metrics = {
            input_width,
            metrics->delete_width,
            alpha,
        };

        if (mano_character_edit_terms_modal_draw_term_row(frame, entry, index,
                                                          row, &row_metrics)) {
            (void)mano_character_term_remove(entry, index);
            break;
        }
    }

    if (count > 0U) {
        const mano_scroll_view_t view = {metrics->rows_height, offset};

        mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                    list_box, view, alpha);
    }
}

void mano_character_edit_terms_modal_draw_notice(
    mano_frame_t *frame, mano_rect_t list_box,
    const mano_terms_layout_t *metrics, float alpha) {
    if (!metrics->has_notice) {
        return;
    }

    const char *notice = metrics->empty ? TR("termsEmpty") : TR("termsLimit");

    mano_screen_label(
        frame,
        (mano_rect_t){list_box.x, mano_rect_bottom(list_box) + TERM_ROW_GAP,
                      list_box.w, metrics->line},
        notice, notice != NULL ? strlen(notice) : 0U, MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT);
}

void mano_character_edit_terms_modal_draw_footer(
    mano_frame_t *frame, mano_game_t *game, mano_rect_t content,
    const mano_modal_list_layout_t *layout, float alpha, bool ready) {
    const float footer_top = content.y + layout->footer_top;
    const char *confirm = TR("commonOk");
    const char *cancel = TR("commonCancel");

    const mano_dialog_labels_t labels = {
        confirm,
        confirm != NULL ? strlen(confirm) : 0U,
        cancel,
        cancel != NULL ? strlen(cancel) : 0U,
    };

    const mano_dialog_look_t look = {false, false, true, alpha};

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame,
        (mano_rect_t){content.x, footer_top, content.w,
                      MANO_THEME_MODAL_FOOTER_HEIGHT},
        labels, look,
        mano_widget_key("character-dialog-confirm",
                        sizeof("character-dialog-confirm") - 1U),
        mano_widget_key("character-dialog-cancel",
                        sizeof("character-dialog-cancel") - 1U));

    if (!ready) {
        return;
    }

    if (mano_form_dialog_confirmed(frame,
                                   action == MANO_DIALOG_ACTION_CONFIRM)) {
        mano_character_edit_confirm_terms_modal(game);
    } else if (mano_form_dialog_cancelled(
                   frame, action == MANO_DIALOG_ACTION_CANCEL)) {
        mano_character_edit_close_terms_modal(game);
    }
}

bool mano_character_edit_terms_modal_draw_term_row(
    mano_frame_t *frame, mano_character_t *entry, size_t index, mano_rect_t row,
    const mano_term_row_metrics_t *metrics) {
    mano_widget_state_t *band =
        mano_frame_state(frame, mano_widget_key_index("term-row", 8U, index));

    mano_frame_approach(
        frame, &band->hover,
        (mano_anim_glide_t){mano_frame_hot(frame, row) ? 1.0F : 0.0F,
                            MANO_HOVER_SPEED});

    if (band->hover > 0.004F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), row,
            mano_color_scaled_alpha(mano_theme_control_hover,
                                    metrics->alpha * band->hover));
    }

    mano_story_term_t *term = mano_character_term_at(entry, index);

    if (term == NULL) {
        return false;
    }

    for (int part = 0; part < 2; ++part) {
        char **slot = part == 0 ? &term->source : &term->target;
        const char *value = *slot != NULL ? *slot : "";
        const size_t size = strlen(value);
        const size_t capacity = size + 128U;
        char *buffer = malloc(capacity);

        if (buffer == NULL) {
            continue;
        }

        memcpy(buffer, value, size + 1U);
        mano_text_buffer_t text = {buffer, size, capacity};

        const mano_rect_t box =
            part == 0 ? (mano_rect_t){row.x, row.y, metrics->input_width, row.h}

                      : (mano_rect_t){row.x + metrics->input_width +
                                          MANO_CHARACTER_BODY_GAP,
                                      row.y, metrics->input_width, row.h};

        const mano_text_input_result_t result =
            mano_text_field_widget_text_input(
                mano_frame_text_fields(frame),
                mano_widget_key_index(part == 0 ? "term-source" : "term-target",
                                      11U, index),
                box, &text, 0U, false, metrics->alpha, MANO_TEXT_CHARSET_ANY);

        if (result.changed) {
            free(*slot);
            *slot = buffer;
        } else {
            free(buffer);
        }
    }

    const char *del = TR("commonDelete");

    const mano_button_style_t del_style = {
        .danger = true,
        .alpha = metrics->alpha,
    };

    return mano_button_widget_button(
        mano_frame_buttons(frame),
        mano_widget_key_index("term-delete", 11U, index),
        (mano_rect_t){
            row.x + ((metrics->input_width + MANO_CHARACTER_BODY_GAP) * 2.0F),
            row.y, metrics->delete_width, row.h},
        del, del != NULL ? strlen(del) : 0U, &del_style);
}
