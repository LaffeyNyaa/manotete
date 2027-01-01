#include "manotete/game/ui/character_edit_voice.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TONE_PANEL_WIDTH 560.0F
#define BODY_TOP_INSET 8.0F
#define BODY_BOTTOM_INSET 8.0F
#define CHANNEL_GAP 8.0F
#define SIDE_BUTTON_EXTRA 8.0F
#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static const char *file_name(const char *path) {
    if (path == NULL) {
        return "";
    }

    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');

    if (backslash != NULL && (slash == NULL || backslash > slash)) {
        slash = backslash;
    }

    return slash != NULL ? slash + 1 : path;
}

void mano_character_edit_open_tone_modal(const mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    snprintf(editor->tone_voice_snapshot, sizeof(editor->tone_voice_snapshot),
             "%s", entry->voice != NULL ? entry->voice : "");

    snprintf(editor->tone_fish_snapshot, sizeof(editor->tone_fish_snapshot),
             "%s",
             entry->fish_audio_voice != NULL ? entry->fish_audio_voice : "");

    editor->tone_modal_open = true;
}

void mano_character_edit_confirm_tone_modal(const mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    if (!editor->tone_modal_open) {
        return;
    }

    mano_character_t *entry = mano_game_current_character(game);

    if (entry != NULL) {
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    editor->tone_modal_open = false;
}

void mano_character_edit_close_tone_modal(const mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    if (!editor->tone_modal_open) {
        return;
    }

    mano_character_t *entry = mano_game_current_character(game);

    if (entry != NULL) {
        char *voice = mano_ui_text_duplicate(
            editor->tone_voice_snapshot, strlen(editor->tone_voice_snapshot));

        char *fish = mano_ui_text_duplicate(editor->tone_fish_snapshot,
                                            strlen(editor->tone_fish_snapshot));

        if (voice != NULL) {
            free(entry->voice);
            entry->voice = voice;
        }

        if (fish != NULL) {
            free(entry->fish_audio_voice);
            entry->fish_audio_voice = fish;
        }

        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    editor->tone_modal_open = false;
}

void mano_character_edit_draw_tone_field(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t content, float top) {
    const char *label = TR("characterTone");
    const size_t label_size = strlen(label);

    const mano_form_field_row_t row = {
        .area = content,
        .top = top,
        .share = {0.0F},
        .label = label,
        .label_size = label_size,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t boxes = mano_form_field_row_begin(frame, &row);

    const float width =
        mano_screen_button_width(
            frame, label, label_size,
            (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                    .padding = 12.0F,
                                    .height = MANO_ROW_HEIGHT}) +

        SIDE_BUTTON_EXTRA;

    if (mano_button_widget_button(mano_frame_buttons(frame),
                                  mano_widget_key("char-tone", 9),
                                  (mano_rect_t){.x = boxes.control.x,
                                                .y = top,
                                                .w = width,
                                                .h = MANO_ROW_HEIGHT},
                                  label, label_size, NULL)) {
        mano_character_edit_open_tone_modal(game);
    }
}

void mano_character_edit_draw_tone_modal(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         float opacity, bool interactive) {
    mano_character_t *entry = mano_game_current_character(game);

    if (entry == NULL) {
        return;
    }

    const float body_content = BODY_TOP_INSET + MANO_ROW_HEIGHT +
                               MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT +
                               BODY_BOTTOM_INSET;

    const float height = MANO_FORM_DIALOG_CONTENT_TOP +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE +
                         MANO_FORM_ROW_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +
                         body_content;

    const char *title = TR("characterTone");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = TONE_PANEL_WIDTH,
                              .height = height,
                              .margin = MANO_SCREEN_PAGE_PADDING_Y},
        title, strlen(title), opacity, interactive && opacity >= 1.0F);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);
    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const mano_rect_t body = {
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = fmaxf(0.0F, footer.y - MANO_FORM_ROW_GAP - content.y)};

    const mano_widget_id_t scroll_id = mano_widget_key("tone-scroll", 11);

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 scroll_id, body, body_content);

    const float track_width = mano_scroll_content_width(body, body_content);

    const mano_rect_t track = {
        .x = body.x, .y = body.y, .w = track_width, .h = body.h};

    const float sample_top = track.y + BODY_TOP_INSET - offset;

    const char *sample = TR("characterVoiceSample");
    const char *import = TR("characterImportVoice");
    const char *none = TR("labelNotSelected");

    const mano_form_field_row_t sample_spec = {
        .area = track,
        .top = sample_top,
        .share = {.value = 0.35F},
        .label = sample,
        .label_size = strlen(sample),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t sample_row =
        mano_form_field_row_begin(frame, &sample_spec);

    const float import_width =
        mano_screen_button_width(
            frame, import, strlen(import),
            (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                    .padding = 12.0F,
                                    .height = MANO_ROW_HEIGHT}) +

        SIDE_BUTTON_EXTRA;

    const mano_rect_t import_box = {.x = mano_rect_right(sample_row.control) -
                                         import_width,
                                    .y = sample_top,
                                    .w = import_width,
                                    .h = MANO_ROW_HEIGHT};

    const char *shown = entry->voice != NULL && entry->voice[0] != '\0'
                            ? file_name(entry->voice)
                            : none;

    mano_screen_label(
        frame,
        (mano_rect_t){.x = sample_row.control.x,
                      .y = sample_top,
                      .w = sample_row.control.w - import_width - CHANNEL_GAP,
                      .h = MANO_ROW_HEIGHT},
        shown, strlen(shown), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT);

    const mano_button_style_t import_style = {.alpha = alpha};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("char-tone-import",
                            sizeof("char-tone-import") - 1U),
            import_box, import, strlen(import), &import_style)) {
        mano_dialog_host_open_dialog(mano_game_dialogs(game),
                                     MANO_DIALOG_KIND_CHARACTER_VOICE,
                                     "filterAudio", 11U, "wav;mp3;ogg", 11U);
    }

    const float fish_top = sample_top + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

    const char *fish = TR("characterFishVoiceId");

    const mano_form_field_row_t fish_spec = {
        .area = track,
        .top = fish_top,
        .share = {.value = 0.35F},
        .label = fish,
        .label_size = strlen(fish),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t fish_row =
        mano_form_field_row_begin(frame, &fish_spec);

    if (entry->fish_audio_voice == NULL) {
        entry->fish_audio_voice = mano_ui_text_duplicate("", 0U);
    }

    mano_text_buffer_t fish_buffer = {
        .data = entry->fish_audio_voice,
        .size = strlen(entry->fish_audio_voice),
        .capacity = strlen(entry->fish_audio_voice) + 1U,
    };

    const mano_text_input_result_t result = mano_screen_text_field(
        frame, mano_widget_key("char-fish-voice-id", 18), fish_row.control,
        &fish_buffer, 64U, alpha, MANO_TEXT_CHARSET_ANY);

    entry->fish_audio_voice = fish_buffer.data;

    if (result.changed) {
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    const mano_scroll_view_t scroll_view = {.content_height = body_content,
                                            .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                scroll_view, alpha);

    const char *confirm = TR("commonOk");
    const char *cancel = TR("commonCancel");

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer,
        (mano_dialog_labels_t){.confirm = confirm,
                               .confirm_size = strlen(confirm),
                               .cancel = cancel,
                               .cancel_size = strlen(cancel)},
        (mano_dialog_look_t){.confirm_primary = false,
                             .confirm_enabled = true,
                             .opacity = alpha},
        mano_widget_key("tone-dialog-confirm", 19),
        mano_widget_key("tone-dialog-cancel", 18));

    if (!mano_dialog_window_ready(shell)) {
        goto cleanup;
    }

    if (mano_form_dialog_confirmed(frame,
                                   action == MANO_DIALOG_ACTION_CONFIRM)) {
        mano_character_edit_confirm_tone_modal(game);
    } else if (mano_form_dialog_cancelled(
                   frame, action == MANO_DIALOG_ACTION_CANCEL)) {
        mano_character_edit_close_tone_modal(game);
    }

cleanup:
    mano_dialog_window_destroy(shell);
}

void mano_character_edit_draw_edit_message(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_rect_t content, float top) {
    const char *message = mano_game_character_editor(game)->message;

    if (message[0] == '\0') {
        return;
    }

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    mano_screen_label(
        frame,
        (mano_rect_t){.x = content.x, .y = top, .w = content.w, .h = line},
        message, strlen(message), MANO_THEME_BODY_SIZE, mano_theme_secondary,
        MANO_TEXT_ALIGN_LEFT);
}
