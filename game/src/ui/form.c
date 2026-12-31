#include "manotete/game/ui/form.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

// A deferred popup owns a copy of its option strings so a caller-built list
// may go out of scope before end_frame draws the panel.
typedef struct mano_option_popup {
    mano_frame_t *frame;
    mano_widget_id_t id;
    mano_rect_t value_box;
    mano_dropdown_option_t *entries;
    char **texts;
    size_t count;
    float reveal;
    float opacity;
    size_t selected;
    bool appear;
} mano_option_popup_t;

static void mano_option_popup_release(mano_option_popup_t *popup) {
    for (size_t i = 0; i < popup->count; ++i) {
        free(popup->texts[i]);
    }

    free(popup->texts);
    free(popup->entries);
    free(popup);
}

static void mano_option_popup_draw(void *userdata) {
    mano_option_popup_t *popup = userdata;

    mano_dropdown_widget_panel(mano_frame_dropdowns(popup->frame), popup->id,
                               popup->value_box, popup->entries, popup->count,
                               popup->reveal, popup->opacity, true,
                               popup->selected, popup->appear);

    mano_option_popup_release(popup);
}

bool mano_form_queue_option_popup(mano_frame_t *frame, mano_widget_id_t id,
                                  mano_rect_t value_box,
                                  const char *const *options, size_t count,
                                  float reveal, float opacity, size_t selected,
                                  bool appear) {
    if (count == 0 || options == NULL) {
        return false;
    }

    mano_option_popup_t *popup = calloc(1, sizeof(*popup));

    if (popup == NULL) {
        return false;
    }

    popup->frame = frame;
    popup->id = id;
    popup->value_box = value_box;
    popup->reveal = reveal;
    popup->opacity = opacity;
    popup->selected = selected;
    popup->appear = appear;
    popup->count = count;
    popup->entries = calloc(count, sizeof(*popup->entries));
    popup->texts = calloc(count, sizeof(*popup->texts));

    if (popup->entries == NULL || popup->texts == NULL) {
        mano_option_popup_release(popup);
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        const char *text = options[i] != NULL ? options[i] : "";
        const size_t size = strlen(text);
        popup->texts[i] = mano_ui_text_duplicate(text, size);

        if (popup->texts[i] == NULL) {
            mano_option_popup_release(popup);
            return false;
        }

        popup->entries[i].text = popup->texts[i];
        popup->entries[i].size = size;
    }

    mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                     mano_option_popup_draw, popup);

    return true;
}

mano_text_result_t mano_form_rename_error_text(const char *reason,
                                               size_t reason_size,
                                               const char *name,
                                               size_t name_size) {
    (void)reason_size;
    (void)name_size;
    const char *key = reason != NULL ? reason : "";
    const char *value = name != NULL ? name : "";
    return mano_locale_format(mano_locale_instance(), key, value);
}

void mano_form_report_name_error(mano_game_t *game, const char *title_key,
                                 size_t title_key_size, const char *reason,
                                 size_t reason_size, const char *name,
                                 size_t name_size) {
    const char *title =
        mano_locale_tr(mano_locale_instance(), title_key, title_key_size);

    const mano_text_result_t message =
        mano_form_rename_error_text(reason, reason_size, name, name_size);

    mano_game_show_error(game, title, title != NULL ? strlen(title) : 0U,
                         message.text,
                         message.text != NULL ? strlen(message.text) : 0U);

    free(message.text);
}

bool mano_form_commit_rename_field(mano_game_t *game,
                                   const mano_rename_commit_t *commit) {
    if (game == NULL || commit == NULL) {
        return false;
    }

    const mano_text_result_t typed =
        mano_screen_buffer_text(commit->buffer, commit->capacity);

    if (typed.status != MANO_OK || typed.text == NULL) {
        return false;
    }

    const bool unchanged =
        typed.text[0] == '\0' ||
        (strlen(typed.text) == commit->stored_size &&
         memcmp(typed.text, commit->stored, commit->stored_size) == 0);

    if (unchanged) {
        free(typed.text);
        return false;
    }

    size_t offset = 0;
    size_t length = 0;
    mano_utf8_trim_ascii(typed.text, strlen(typed.text), &offset, &length);

    const size_t name_size = length;
    char *value = malloc(name_size + 1U);

    if (value == NULL) {
        free(typed.text);
        return false;
    }

    memcpy(value, typed.text + offset, name_size);
    value[name_size] = '\0';
    free(typed.text);

    const bool same_as_stored =
        name_size == commit->stored_name_size &&
        memcmp(value, commit->stored_name, name_size) == 0 &&
        name_size == commit->stored_id_size &&
        memcmp(value, commit->stored_id, name_size) == 0;

    if (same_as_stored) {
        mano_screen_store_text(commit->buffer, commit->capacity,
                               commit->stored_name, commit->stored_name_size);

        free(value);
        return false;
    }

    char *old_id = NULL;

    if (commit->stored_id_size > 0) {
        old_id = malloc(commit->stored_id_size + 1U);

        if (old_id != NULL) {
            memcpy(old_id, commit->stored_id, commit->stored_id_size);
            old_id[commit->stored_id_size] = '\0';
        }
    }

    const char *failure = commit->rename != NULL
                              ? commit->rename(value, name_size, commit->user)
                              : NULL;

    if (failure != NULL && failure[0] != '\0') {
        if (commit->inline_message != NULL &&
            commit->inline_message_capacity > 0) {
            commit->inline_message[0] = '\0';
        }

        mano_screen_store_text(commit->buffer, commit->capacity,
                               commit->stored_name, commit->stored_name_size);

        mano_form_report_name_error(game, commit->title_key,
                                    commit->title_key_size, failure,
                                    strlen(failure), value, name_size);

        free(old_id);
        free(value);
        return false;
    }

    if (commit->inline_message != NULL && commit->inline_message_capacity > 0) {
        commit->inline_message[0] = '\0';
    }

    if (commit->succeeded != NULL) {
        commit->succeeded(old_id != NULL ? old_id : "", commit->stored_id_size,
                          commit->user);
    }

    free(old_id);
    free(value);
    return true;
}

mano_row_boxes_t mano_form_split_row(mano_rect_t area, float top,
                                     mano_row_share_t share) {
    const float fraction = share.value > 0.0F ? share.value : 0.34F;
    const float label_width = area.w * fraction;
    mano_row_boxes_t result;

    result.label = (mano_rect_t){
        .x = area.x,
        .y = top,
        .w = label_width,
        .h = MANO_ROW_HEIGHT,
    };

    result.control = (mano_rect_t){
        .x = area.x + label_width,
        .y = top,
        .w = area.w - label_width,
        .h = MANO_ROW_HEIGHT,
    };

    return result;
}

mano_rect_t mano_form_contain_box(mano_rect_t box, float aspect) {
    if (aspect <= 0.0F || mano_rect_empty(box)) {
        return box;
    }

    const float box_aspect = box.w / box.h;

    if (box_aspect > aspect) {
        const float width = box.h * aspect;

        return (mano_rect_t){
            .x = box.x + ((box.w - width) * 0.5F),
            .y = box.y,
            .w = width,
            .h = box.h,
        };
    }

    const float height = box.w / aspect;

    return (mano_rect_t){
        .x = box.x,
        .y = box.y + ((box.h - height) * 0.5F),
        .w = box.w,
        .h = height,
    };
}

bool mano_form_toggle_row(mano_frame_t *frame, mano_row_boxes_t row,
                          mano_toggle_row_look_t look) {
    // Compatibility wrapper over the checkbox row component: the row band is
    // the hit target and the checkbox id carries the animated state, so the
    // old separate row id is no longer used.
    const float band_width = row.label.w + row.control.w;
    const float share = band_width > 0.0F ? row.label.w / band_width : 0.0F;

    const mano_form_check_row_t spec = {
        .area = {.x = row.label.x,
                 .y = row.label.y,
                 .w = band_width,
                 .h = row.label.h},
        .top = row.label.y,
        .share = {.value = share},
        .id = look.box_id,
        .label = look.label,
        .label_size = look.label != NULL ? strlen(look.label) : 0U,
        .value = look.value,
        .enabled = look.enabled,
        .opacity = look.opacity,
        .caption_shift = look.caption_shift,
    };

    return mano_form_check_row(frame, &spec);
}

void mano_form_section_title(mano_frame_t *frame, mano_rect_t area, float top,
                             const char *text, size_t text_size) {
    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SECTION_SIZE, mano_theme_body_text, MANO_TEXT_ALIGN_LEFT,
        MANO_FORM_SECTION_HEIGHT, MANO_FONT_FACE_TITLE);

    const mano_rect_t box = {
        .x = area.x + 13.0F,
        .y = top,
        .w = area.w - 13.0F,
        .h = MANO_FORM_SECTION_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, text,
                                   text_size, &style);
}

void mano_form_elided_label(mano_frame_t *frame, mano_rect_t box,
                            const char *text, size_t text_size, int size,
                            mano_color_t tint, mano_text_align_t align) {
    const mano_text_style_t style =
        mano_make_text_style(size, tint, align, box.h, MANO_FONT_FACE_BODY);

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    char *elided = NULL;

    if (mano_text_engine_elide(engine, text, text_size, &style,
                               box.w > 0.0F ? box.w : 0.0F, MANO_TEXT_ELIDE_END,
                               &elided) == MANO_OK &&
        elided != NULL) {
        mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, elided,
                                       strlen(elided), &style);

        free(elided);
    } else {
        mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, text,
                                       text_size, &style);
    }
}

mano_text_input_result_t
mano_form_password_field(mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t box, mano_text_buffer_t *text,
                         size_t max_length, float opacity) {
    return mano_text_field_widget_text_input(mano_frame_text_fields(frame), id,
                                             box, text, max_length, true,
                                             opacity, MANO_TEXT_CHARSET_ANY);
}

float mano_form_dropdown_reveal(mano_frame_t *frame, mano_widget_id_t id,
                                bool open) {
    mano_widget_state_t *state = mano_frame_state(frame, id);

    mano_frame_approach(frame, &state->reveal,
                        (mano_anim_glide_t){
                            .target = open ? 1.0F : 0.0F,
                            .speed = 14.0F,
                        });

    return state->reveal;
}

int mano_form_dropdown_animated(mano_frame_t *frame, mano_widget_id_t id,
                                mano_rect_t value_box,
                                const char *const *options, size_t count,
                                mano_dropdown_state_t *state, float opacity) {
    return mano_dropdown_animate(frame, id, value_box, options, count, state,
                                 NULL, NULL, opacity);
}

void mano_form_dropdown_field(mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t value_box, const char *const *options,
                              size_t count, mano_dropdown_state_t *state,
                              mano_dropdown_pick_fn on_pick, void *user,
                              bool enabled, float opacity) {
    const mano_dropdown_field_spec_t spec = {
        .id = id,
        .value_box = value_box,
        .options = options,
        .count = count,
        .state = state,
        .on_pick = on_pick,
        .pick_user = user,
        .look = {.enabled = enabled, .opacity = opacity},
    };

    mano_dropdown_field_draw(frame, &spec);
}

void mano_form_dropdown_field_covered(mano_frame_t *frame, mano_widget_id_t id,
                                      mano_rect_t value_box,
                                      const char *const *options, size_t count,
                                      mano_dropdown_state_t *state,
                                      mano_dropdown_pick_fn on_pick, void *user,
                                      mano_panel_block_t *covered,
                                      mano_dropdown_look_t look) {
    const mano_dropdown_field_spec_t spec = {
        .id = id,
        .value_box = value_box,
        .options = options,
        .count = count,
        .state = state,
        .on_pick = on_pick,
        .pick_user = user,
        .covered = covered,
        .look = look,
    };

    mano_dropdown_field_draw(frame, &spec);
}

mano_rect_t mano_form_dialog_panel(mano_frame_t *frame, mano_rect_t box,
                                   const char *title, size_t title_size,
                                   float opacity) {
    const float alpha = mano_modal_alpha(opacity);

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), box,
                                       (mano_panel_look_t){
                                           .face = mano_theme_dialog,
                                           .line = mano_theme_border_strong,
                                           .radius = MANO_THEME_PANEL_RADIUS,
                                       },
                                       alpha);

    const float inset = MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;
    const float content_x = box.x + inset;
    const float content_w = box.w - (inset * 2.0F);
    const float title_top = box.y + inset;

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SECTION_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_FORM_DIALOG_TITLE_HEIGHT,
        MANO_FONT_FACE_TITLE);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame),
                                   (mano_rect_t){
                                       .x = content_x,
                                       .y = title_top,
                                       .w = content_w,
                                       .h = MANO_FORM_DIALOG_TITLE_HEIGHT,
                                   },
                                   title, title_size, &style);

    const float line_y = title_top + MANO_FORM_DIALOG_TITLE_HEIGHT +
                         MANO_FORM_DIALOG_TITLE_PADDING;

    mano_surface_painter_divider_h(mano_frame_surfaces(frame),
                                   (mano_point_t){.x = content_x, .y = line_y},
                                   content_w, mano_theme_border, alpha);

    const float top = box.y + MANO_FORM_DIALOG_CONTENT_TOP;

    return (mano_rect_t){
        .x = content_x,
        .y = top,
        .w = content_w,
        .h = mano_rect_bottom(box) - inset - top,
    };
}

mano_dialog_action_t mano_form_dialog_footer(mano_frame_t *frame,
                                             mano_rect_t area,
                                             mano_dialog_labels_t labels,
                                             mano_dialog_look_t look,
                                             mano_widget_id_t confirm_id,
                                             mano_widget_id_t cancel_id) {
    const float gap = 8.0F;
    const bool single = labels.cancel == NULL || labels.cancel_size == 0U;
    const float width = single ? area.w : (area.w - gap) * 0.5F;

    const mano_button_style_t confirm_style = {
        .primary = look.confirm_primary && !look.confirm_danger,
        .danger = look.confirm_danger,
        .disabled = !look.confirm_enabled,
        .font_size = MANO_THEME_BODY_SIZE,
        .align = MANO_TEXT_ALIGN_CENTER,
        .alpha = look.opacity,
        .face_alpha = 1.0F,
    };

    const bool confirmed = mano_button_widget_button(
        mano_frame_buttons(frame), confirm_id,
        (mano_rect_t){
            .x = area.x,
            .y = area.y,
            .w = width,
            .h = area.h,
        },
        labels.confirm, labels.confirm_size, &confirm_style);

    if (single) {
        return confirmed ? MANO_DIALOG_ACTION_CONFIRM : MANO_DIALOG_ACTION_NONE;
    }

    if (confirmed) {
        return MANO_DIALOG_ACTION_CONFIRM;
    }

    const mano_button_style_t cancel_style = {
        .font_size = MANO_THEME_BODY_SIZE,
        .align = MANO_TEXT_ALIGN_CENTER,
        .alpha = look.opacity,
        .face_alpha = 1.0F,
    };

    if (mano_button_widget_button(mano_frame_buttons(frame), cancel_id,
                                  (mano_rect_t){
                                      .x = area.x + width + gap,
                                      .y = area.y,
                                      .w = width,
                                      .h = area.h,
                                  },
                                  labels.cancel, labels.cancel_size,
                                  &cancel_style)) {
        return MANO_DIALOG_ACTION_CANCEL;
    }

    return MANO_DIALOG_ACTION_NONE;
}

bool mano_form_dialog_confirmed(mano_frame_t *frame, bool confirm_button) {
    return confirm_button || mano_screen_enter_pressed(frame);
}

bool mano_form_dialog_cancelled(mano_frame_t *frame, bool cancel_button) {
    return cancel_button || mano_screen_escape_pressed(frame);
}
