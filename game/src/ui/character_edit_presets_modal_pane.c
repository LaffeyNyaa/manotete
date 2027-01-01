#include "manotete/game/ui/character_edit_presets_modal_pane.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/preset_voice_row.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define FIELD_GAP 6.0F
#define CAPTION_GAP 14.0F
#define VOICE_GAP 14.0F

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

typedef struct mano_preset_voice_ctx {
    mano_game_t *game;
    const mano_character_t *entry;
    size_t index;
    const char *identity;
} mano_preset_voice_ctx_t;

static void on_play(void *user) {
    mano_preset_voice_ctx_t *ctx = user;

    const mano_preset_t *item =
        mano_character_preset_const_at(ctx->entry, ctx->index);

    if (item == NULL || item->voice == NULL || item->voice[0] == '\0') {
        return;
    }

    const mano_voice_preview_t *preview =
        ctx->game != NULL && mano_game_character_view(ctx->game) != NULL
            ? mano_game_character_view(ctx->game)->preset_preview
            : NULL;

    const bool previewing =
        preview != NULL && mano_voice_preview_active(preview) &&
        strcmp(mano_voice_preview_source(preview), ctx->identity) == 0;

    if (previewing) {
        mano_voice_preview_stop(
            mano_game_character_view(ctx->game)->preset_preview);

        return;
    }

    const mano_text_result_t path = mano_store_path(
        mano_game_data(ctx->game), item->voice, strlen(item->voice));

    if (path.status == MANO_OK && path.text != NULL) {
        mano_voice_preview_play(
            mano_game_character_view(ctx->game)->preset_preview,
            mano_game_audio(ctx->game), ctx->identity, strlen(ctx->identity),
            path.text, strlen(path.text));
    }

    free(path.text);
}

static void on_import(void *user) {
    mano_preset_voice_ctx_t *ctx = user;

    const mano_preset_t *item =
        mano_character_preset_const_at(ctx->entry, ctx->index);

    if (item == NULL) {
        return;
    }

    const char *name = item->name != NULL ? item->name : "";

    mano_screen_store_text(
        mano_game_character_editor(ctx->game)->preset_voice_target,
        sizeof(mano_game_character_editor(ctx->game)->preset_voice_target),
        name, strlen(name));

    mano_game_character_editor(ctx->game)->presets_message[0] = '\0';

    mano_dialog_host_open_dialog(mano_game_dialogs(ctx->game),
                                 MANO_DIALOG_KIND_CHARACTER_PRESET_VOICE,
                                 "filterAudio", 11U, "wav;mp3;ogg", 11U);
}

static void on_remove(void *user) {
    mano_preset_voice_ctx_t *ctx = user;

    mano_preset_t *item =
        mano_character_preset_at((mano_character_t *)ctx->entry, ctx->index);

    if (item == NULL) {
        return;
    }

    free(item->voice);
    item->voice = NULL;
    mano_game_character_editor(ctx->game)->presets_message[0] = '\0';
    const mano_character_state_t *view = mano_game_character_view(ctx->game);

    if (view != NULL && view->preset_preview != NULL) {
        mano_voice_preview_stop(view->preset_preview);
    }
}

void mano_character_edit_draw_preset_detail(const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            mano_character_t *entry,
                                            const mano_character_state_t *view,
                                            mano_rect_t pane, float body_bottom,
                                            bool ready, float alpha) {
    if (view->preset_index >= mano_character_preset_count(entry)) {
        return;
    }

    mano_preset_t *item = mano_character_preset_at(entry, view->preset_index);

    if (item == NULL) {
        return;
    }

    const float label_share = mano_preset_voice_row_label_share(frame, pane);

    const char *name_label = TR("presetsName");

    const mano_form_field_row_t name_spec = {
        .area = pane,
        .top = pane.y,
        .share = {label_share},
        .label = name_label,
        .label_size = name_label != NULL ? strlen(name_label) : 0U,
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t name_row =
        mano_form_field_row_begin(frame, &name_spec);

    mano_text_buffer_t name = {
        item->name != NULL ? item->name : "",
        item->name != NULL ? strlen(item->name) : 0U,
        item->name != NULL ? MANO_PRESET_NAME_CAPACITY : 0U,
    };

    if (item->name != NULL) {
        const mano_text_input_result_t result = mano_screen_text_field(
            frame, mano_widget_key("preset-name", 11U), name_row.control, &name,
            MANO_PRESET_NAME_CAPACITY, alpha, MANO_TEXT_CHARSET_ANY);

        if (result.changed) {
            mano_game_character_editor(game)->presets_message[0] = '\0';
        }
    }

    const mano_text_style_t small =
        mano_make_text_style(MANO_THEME_SMALL_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &small);

    const float speech_caption_top = pane.y + MANO_ROW_HEIGHT + CAPTION_GAP;
    const char *speech_label = TR("presetsSpeech");

    mano_screen_label(
        frame, (mano_rect_t){pane.x, speech_caption_top, pane.w, line},
        speech_label, speech_label != NULL ? strlen(speech_label) : 0U,
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT);

    const mano_row_boxes_t voice_probe =
        mano_form_split_row(pane, 0.0F, (mano_row_share_t){label_share});

    const mano_preset_voice_boxes_t probe =
        mano_preset_voice_row_measure_boxes(frame, voice_probe.control, 0.0F);

    const float voice_top = body_bottom - probe.block_height;
    const float speech_top = speech_caption_top + line + FIELD_GAP;

    const mano_rect_t speech_box = {
        pane.x,
        speech_top,
        pane.w,
        fmaxf(0.0F, voice_top - speech_top - VOICE_GAP),
    };

    mano_text_buffer_t speech = {
        item->text != NULL ? item->text : "",
        item->text != NULL ? strlen(item->text) : 0U,
        item->text != NULL ? MANO_PRESET_TEXT_CAPACITY : 0U,
    };

    if (item->text != NULL) {
        const mano_text_input_result_t result = mano_text_area_widget_text_area(
            mano_frame_text_areas(frame), mano_widget_key("preset-speech", 13U),
            speech_box, &speech, MANO_PRESET_TEXT_CAPACITY, ready, alpha);

        if (result.changed) {
            mano_game_character_editor(game)->presets_message[0] = '\0';
        }
    }

    const char *voice_label = TR("presetsVoice");

    const mano_form_field_row_t voice_spec = {
        .area = pane,
        .top = voice_top,
        .share = {label_share},
        .label = voice_label,
        .label_size = voice_label != NULL ? strlen(voice_label) : 0U,
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t voice_row =
        mano_form_field_row_begin(frame, &voice_spec);

    const mano_preset_voice_boxes_t boxes = mano_preset_voice_row_measure_boxes(
        frame, voice_row.control, voice_top);

    mano_preset_voice_row_draw_display(
        frame, boxes.display, item->voice,
        item->voice != NULL ? strlen(item->voice) : 0U, alpha);

    const char *identity = entry->id != NULL ? entry->id : "";
    char digits[32];

    const int written =
        snprintf(digits, sizeof(digits), "%zu", view->preset_index);

    const char *voice = item->voice != NULL ? item->voice : "";

    const size_t identity_size = strlen(identity) + 1U +
                                 (written > 0 ? (size_t)written : 0U) + 1U +
                                 strlen(voice);

    char *key = malloc(identity_size + 1U);

    if (key == NULL) {
        return;
    }

    snprintf(key, identity_size + 1U, "%s\n%zu\n%s", identity,
             view->preset_index, voice);

    const mano_voice_preview_t *preview = view->preset_preview;

    const bool previewing =
        preview != NULL && mano_voice_preview_active(preview) &&
        strcmp(mano_voice_preview_source(preview), key) == 0;

    mano_preset_voice_ctx_t ctx = {game, entry, view->preset_index, key};

    const mano_preset_voice_actions_t actions = {
        .play = on_play,
        .import_voice = on_import,
        .remove_voice = on_remove,
        .user = &ctx,
    };

    mano_preset_voice_row_draw_buttons(
        frame, &boxes, item->voice != NULL && item->voice[0] != '\0',
        previewing, alpha, ready, &actions);

    free(key);
}

void mano_character_edit_sync_preset_preview(const mano_game_t *game,
                                             const mano_character_t *entry,
                                             const mano_character_state_t *view,
                                             bool ready) {
    if (view->preset_preview == NULL) {
        return;
    }

    if (!mano_voice_preview_active(view->preset_preview)) {
        return;
    }

    const char *identity = entry->id != NULL ? entry->id : "";
    const char *voice = "";

    if (view->preset_index < mano_character_preset_count(entry)) {
        const mano_preset_t *item =
            mano_character_preset_const_at(entry, view->preset_index);

        if (item != NULL && item->voice != NULL) {
            voice = item->voice;
        }
    }

    const size_t key_size = strlen(identity) + strlen(voice) + 64U;
    char *key = malloc(key_size);

    if (key == NULL) {
        return;
    }

    snprintf(key, key_size, "%s\n%zu\n%s", identity, view->preset_index, voice);

    if (!ready ||
        strcmp(mano_voice_preview_source(view->preset_preview), key) != 0) {
        mano_voice_preview_stop(view->preset_preview);
    }

    free(key);
    (void)game;
}
