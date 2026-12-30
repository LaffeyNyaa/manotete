#include "manotete/game/ui/character_edit_expressions_modal.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)
#define CHECKBOX_SIZE 24.0F

void mano_character_edit_expression_modal_open(mano_game_t *game,
                                               mano_character_state_t *view,
                                               bool is_new, size_t index) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    editor->expression_modal_open = true;
    editor->expression_is_new = is_new;
    editor->expression_index = index;
    editor->expression_name[0] = '\0';
    editor->expression_sprite[0] = '\0';
    editor->expression_non_humanoid = false;
    editor->message[0] = '\0';

    const mano_expression_t *item =
        !is_new && entry != NULL
            ? mano_character_expression_const_at(entry, index)
            : NULL;

    if (item != NULL) {
        mano_screen_store_text(editor->expression_name,
                               sizeof(editor->expression_name),
                               item->name != NULL ? item->name : "",
                               item->name != NULL ? strlen(item->name) : 0U);

        mano_screen_store_text(
            editor->expression_sprite, sizeof(editor->expression_sprite),
            item->sprite != NULL ? item->sprite : "",
            item->sprite != NULL ? strlen(item->sprite) : 0U);

        editor->expression_non_humanoid = item->non_humanoid;
    }

    view->gender_open = false;
    view->tts_open = false;
}

void mano_character_edit_expression_modal_close(mano_game_t *game) {
    mano_game_character_editor(game)->expression_modal_open = false;
}

void mano_character_edit_expression_modal_apply(mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    if (editor->expression_name[0] == '\0') {
        const char *hint = TR("errNameEmpty");

        mano_screen_store_text(editor->message, sizeof(editor->message), hint,
                               hint != NULL ? strlen(hint) : 0U);

        return;
    }

    if (editor->expression_sprite[0] == '\0') {
        const char *hint = TR("hintImportSpriteFirst");

        mano_screen_store_text(editor->message, sizeof(editor->message), hint,
                               hint != NULL ? strlen(hint) : 0U);

        return;
    }

    if (editor->expression_is_new) {
        mano_expression_t *item = mano_character_expression_add(
            entry, editor->expression_name, strlen(editor->expression_name),
            editor->expression_sprite, strlen(editor->expression_sprite));

        if (item != NULL) {
            item->non_humanoid = editor->expression_non_humanoid;
        }
    } else {
        mano_expression_t *item =
            mano_character_expression_at(entry, editor->expression_index);

        if (item != NULL) {
            char *name = mano_ui_text_duplicate(
                editor->expression_name, strlen(editor->expression_name));

            char *sprite = mano_ui_text_duplicate(
                editor->expression_sprite, strlen(editor->expression_sprite));

            if (name != NULL && sprite != NULL) {
                free(item->name);
                free(item->sprite);
                item->name = name;
                item->sprite = sprite;
                item->non_humanoid = editor->expression_non_humanoid;
            } else {
                free(name);
                free(sprite);
            }
        }
    }

    (void)mano_store_character_save(mano_game_data(game), entry);
    mano_character_edit_expression_modal_close(game);
}

mano_character_expression_modal_layout_t
mano_character_edit_expression_modal_measure(mano_frame_t *frame,
                                             bool has_message) {
    mano_character_expression_modal_layout_t metrics = {0};

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    metrics.message_line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    const float message_block =
        has_message ? MANO_CHARACTER_BODY_GAP + metrics.message_line : 0.0F;

    const float body_content =
        8.0F + MANO_ROW_HEIGHT + MANO_CHARACTER_BODY_GAP +
        MANO_CHARACTER_EXPRESSION_PREVIEW_HEIGHT + MANO_CHARACTER_BODY_GAP +
        MANO_ROW_HEIGHT + MANO_CHARACTER_BODY_GAP + MANO_ROW_HEIGHT +
        message_block;

    const mano_modal_layout_input_t input = {
        .dialog_overhead = MANO_FORM_DIALOG_CONTENT_TOP +
                           MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE,
        .fixed_body =
            MANO_CHARACTER_MESSAGE_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT,
        .rows_height = body_content,
        .footer_gap = MANO_CHARACTER_MESSAGE_GAP,
        .clamp_to_viewport = false,
    };

    metrics.list = mano_modal_list_layout(input);
    return metrics;
}

void mano_character_edit_expression_modal_draw_name_and_preview(
    mano_game_t *game, mano_frame_t *frame, mano_rect_t content,
    const mano_character_name_preview_row_t *row, float alpha) {
    const char *label = TR("expressionName");

    const mano_row_boxes_t boxes = mano_form_split_row(
        (mano_rect_t){content.x, content.y, row->track_width, content.h},
        row->row_top, (mano_row_share_t){0.0F});

    mano_screen_field_label(frame, boxes.label, label,
                            label != NULL ? strlen(label) : 0U, alpha,
                            MANO_SCREEN_FIELD_CAPTION_SHIFT);

    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    mano_text_buffer_t text = {editor->expression_name,
                               strlen(editor->expression_name),
                               sizeof(editor->expression_name)};

    (void)mano_text_field_widget_text_input(
        mano_frame_text_fields(frame), mano_widget_key("expression-name", 15),
        boxes.control, &text, sizeof(editor->expression_name) - 1U, false,
        alpha, MANO_TEXT_CHARSET_ANY);

    const mano_rect_t preview = {
        content.x,
        row->row_top + MANO_ROW_HEIGHT + MANO_CHARACTER_BODY_GAP,
        row->track_width,
        MANO_CHARACTER_EXPRESSION_PREVIEW_HEIGHT,
    };

    if (editor->expression_sprite[0] == '\0') {
        return;
    }

    const mano_texture_id_t texture =
        mano_game_resolve_texture(game, editor->expression_sprite);

    if (texture == MANO_TEXTURE_NONE) {
        return;
    }

    const mano_pixel_size_t size =
        mano_renderer_texture_size(mano_game_gpu(game), texture);

    if (size.width <= 0 || size.height <= 0) {
        return;
    }

    const float aspect = (float)size.width / (float)size.height;
    const mano_rect_t target = mano_form_contain_box(preview, aspect);
    const mano_color_t tint = {255U, 255U, 255U, (uint8_t)(alpha * 255.0F)};
    const mano_image_style_t style = {.tint = tint, .cover = false};

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         texture, target, style, aspect);
}

void mano_character_edit_expression_modal_draw_controls(
    mano_game_t *game, mano_frame_t *frame, mano_rect_t content,
    float track_width, float preview_bottom,
    const mano_character_expression_modal_layout_t *metrics, float alpha) {
    const mano_rect_t track = {content.x, content.y, track_width, content.h};

    const mano_rect_t import_box = {
        content.x,
        preview_bottom + MANO_CHARACTER_BODY_GAP,
        track_width,
        MANO_ROW_HEIGHT,
    };

    const char *import_label = TR("characterImportSprite");

    const mano_button_style_t import_style = {
        false, false, false, 0, MANO_TEXT_ALIGN_CENTER, alpha, 1.0F,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("expression-import",
                            sizeof("expression-import") - 1U),
            import_box, import_label,
            import_label != NULL ? strlen(import_label) : 0U, &import_style)) {
        mano_dialog_host_open_dialog(
            mano_game_dialogs(game), MANO_DIALOG_KIND_CHARACTER_SPRITE,
            "filterImages", sizeof("filterImages") - 1U, "jpg;jpeg;png;webp",
            sizeof("jpg;jpeg;png;webp") - 1U);
    }

    const float framing_top =
        mano_rect_bottom(import_box) + MANO_CHARACTER_BODY_GAP;

    const char *framing_label = TR("expressionNonHumanoidSprite");

    const mano_toggle_row_look_t look = {
        .row_id = mano_widget_key("expression-framing-row",
                                  sizeof("expression-framing-row") - 1U),
        .box_id = mano_widget_key("expression-framing",
                                  sizeof("expression-framing") - 1U),
        .label = framing_label,
        .label_size = framing_label != NULL ? strlen(framing_label) : 0U,
        .value = mano_game_character_editor(game)->expression_non_humanoid,
        .enabled = true,
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    if (mano_form_toggle_row(
            frame,
            mano_form_split_row(track, framing_top, (mano_row_share_t){0.0F}),
            look)) {
        mano_game_character_editor(game)->expression_non_humanoid =
            !mano_game_character_editor(game)->expression_non_humanoid;
    }

    const float message_top = framing_top +
                              ((MANO_ROW_HEIGHT + CHECKBOX_SIZE) * 0.5F) +
                              MANO_CHARACTER_BODY_GAP;

    const char *message = mano_game_character_editor(game)->message;

    if (message[0] != '\0') {
        const mano_rect_t message_box = {
            content.x,
            message_top,
            track_width,
            metrics->message_line,
        };

        mano_screen_label(frame, message_box, message, strlen(message), 18,
                          mano_color_scaled_alpha(mano_theme_error, alpha),
                          MANO_TEXT_ALIGN_LEFT);
    }
}

void mano_character_edit_expression_modal_draw_footer(mano_game_t *game,
                                                      mano_frame_t *frame,
                                                      mano_rect_t content,
                                                      float footer_top,
                                                      float alpha, bool ready) {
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
        mano_widget_key("expressions-dialog-confirm",
                        sizeof("expressions-dialog-confirm") - 1U),
        mano_widget_key("expressions-dialog-cancel", 25));

    if (!ready) {
        return;
    }

    if (mano_form_dialog_confirmed(frame,
                                   action == MANO_DIALOG_ACTION_CONFIRM)) {
        mano_character_edit_expression_modal_apply(game);
    } else if (mano_form_dialog_cancelled(
                   frame, action == MANO_DIALOG_ACTION_CANCEL)) {
        mano_character_edit_expression_modal_close(game);
    }
}
