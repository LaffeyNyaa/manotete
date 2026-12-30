#include "manotete/game/ui/character_edit_fields.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/character_edit_color.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_character_state_init(mano_character_state_t *view) {
    memset(view, 0, sizeof(*view));
    view->synced_character = SIZE_MAX;
    view->expressions_fade = (mano_fade_t){.speed = 7.0F};
    view->expression_modal = (mano_fade_t){.speed = 8.0F};
    view->terms_modal = (mano_fade_t){.speed = 8.0F};
    view->presets_modal = (mano_fade_t){.speed = 8.0F};
    view->tone_modal = (mano_fade_t){.speed = 8.0F};
    view->delete_modal = (mano_fade_t){.speed = 8.0F};
    view->package_message_modal = (mano_fade_t){.speed = 8.0F};
    view->gender_index = 1;
    view->preset_preview = mano_voice_preview_create();
    (void)mano_ui_text_set(&view->name, "", 0U);
    (void)mano_ui_text_set(&view->persona, "", 0U);
    (void)mano_ui_text_set(&view->red, "0", 1U);
    (void)mano_ui_text_set(&view->green, "0", 1U);
    (void)mano_ui_text_set(&view->blue, "0", 1U);
}

void mano_character_state_destroy(mano_character_state_t *view) {
    if (view == NULL) {
        return;
    }

    free(view->synced_id);
    free(view->options_language);
    free(view->preset_preview_source);
    mano_voice_preview_destroy(view->preset_preview);
    free(view->name.data);
    free(view->persona.data);
    free(view->red.data);
    free(view->green.data);
    free(view->blue.data);
    free(view->expressions.slots);
    mano_label_list_destroy(&view->gender_options);
    mano_label_list_destroy(&view->tts_options);
    memset(view, 0, sizeof(*view));
}

size_t mano_character_edit_gender_option_count(void) { return 3U; }

void mano_character_edit_sync_character(mano_character_state_t *view,
                                        const mano_character_t *entry) {
    free(view->synced_id);

    view->synced_id =
        mano_ui_text_duplicate(entry->id != NULL ? entry->id : "",
                               entry->id != NULL ? strlen(entry->id) : 0U);

    (void)mano_ui_text_set(&view->name, entry->name != NULL ? entry->name : "",
                           entry->name != NULL ? strlen(entry->name) : 0U);

    (void)mano_ui_text_set(
        &view->persona, entry->persona != NULL ? entry->persona : "",
        entry->persona != NULL ? strlen(entry->persona) : 0U);

    char channel[8];
    (void)snprintf(channel, sizeof(channel), "%u", (unsigned)entry->color[0]);
    (void)mano_ui_text_set(&view->red, channel, strlen(channel));
    (void)snprintf(channel, sizeof(channel), "%u", (unsigned)entry->color[1]);
    (void)mano_ui_text_set(&view->green, channel, strlen(channel));
    (void)snprintf(channel, sizeof(channel), "%u", (unsigned)entry->color[2]);
    (void)mano_ui_text_set(&view->blue, channel, strlen(channel));

    view->gender_index = (int)entry->gender;

    if (view->gender_index < 0 ||
        (size_t)view->gender_index >=
            mano_character_edit_gender_option_count()) {
        view->gender_index = 0;
    }

    view->tts_index = (int)entry->speech_language;

    if (view->tts_index < 0 ||
        view->tts_index >= (int)MANO_TTS_LANGUAGE_COUNT) {
        view->tts_index = 0;
    }

    view->gender_open = false;
    view->tts_open = false;
    memset(&view->expressions, 0, sizeof(view->expressions));
}

static const char *on_rename(const char *value, size_t value_size, void *user) {
    struct {
        mano_game_t *game;
    } *ctx = user;

    return mano_rename_character(
        mano_game_data(ctx->game),
        mano_game_character_editor(ctx->game)->character_index, value,
        value_size);
}

static void on_renamed(const char *old_id, size_t old_id_size, void *user) {
    (void)old_id;
    (void)old_id_size;

    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } *ctx = user;

    (void)mano_ui_text_set(
        &ctx->view->name, ctx->entry->name != NULL ? ctx->entry->name : "",
        ctx->entry->name != NULL ? strlen(ctx->entry->name) : 0U);
}

void mano_character_edit_commit_name(mano_game_t *game,
                                     mano_character_state_t *view,
                                     mano_character_t *entry) {
    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } ctx = {game, view, entry};

    const char *stored = entry->name != NULL ? entry->name : "";
    const char *stored_id = entry->id != NULL ? entry->id : "";

    const mano_rename_commit_t commit = {
        .buffer = view->name.data,
        .capacity = view->name.capacity,
        .inline_message = mano_game_character_editor(game)->message,
        .inline_message_capacity =
            sizeof(mano_game_character_editor(game)->message),
        .stored = stored,
        .stored_size = strlen(stored),
        .stored_name = stored,
        .stored_name_size = strlen(stored),
        .stored_id = stored_id,
        .stored_id_size = strlen(stored_id),
        .title_key = "characterEdit",
        .title_key_size = 13U,
        .rename = on_rename,
        .succeeded = on_renamed,
        .user = &ctx,
    };

    (void)mano_form_commit_rename_field(game, &commit);
}

void mano_character_edit_tint_input_text(mano_frame_t *frame,
                                         mano_widget_id_t id, mano_rect_t box) {
    (void)id;
    (void)box;

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        box, mano_color_scaled_alpha(mano_theme_error, 0.35F));
}

void mano_character_edit_sync_option_labels(mano_character_state_t *view) {
    const char *language = mano_locale_language(mano_locale_instance());

    if (view->options_language != NULL && language != NULL &&
        strcmp(view->options_language, language) == 0 &&
        view->gender_options.count > 0U && view->tts_options.count > 0U) {
        return;
    }

    free(view->options_language);

    view->options_language =
        mano_ui_text_duplicate(language != NULL ? language : "",
                               language != NULL ? strlen(language) : 0U);

    mano_label_list_destroy(&view->gender_options);
    mano_label_list_destroy(&view->tts_options);

    const char *genders[3] = {TR("genderMale"), TR("genderFemale"),
                              TR("genderOther")};

    for (size_t index = 0U; index < 3U; ++index) {
        (void)mano_label_list_push(&view->gender_options, genders[index],
                                   strlen(genders[index]));
    }

    const char *languages[MANO_TTS_LANGUAGE_COUNT] = {
        "Original", "Chinese",  "English", "German", "Italian", "Portuguese",
        "Spanish",  "Japanese", "Korean",  "French", "Russian",
    };

    for (size_t index = 0U; index < MANO_TTS_LANGUAGE_COUNT; ++index) {
        (void)mano_label_list_push(&view->tts_options, languages[index],
                                   strlen(languages[index]));
    }
}

void mano_character_edit_draw_labels(mano_frame_t *frame, mano_rect_t name_row,
                                     mano_rect_t color_row,
                                     mano_rect_t gender_row,
                                     mano_rect_t tts_row) {
    const char *labels[4] = {
        TR("characterName"),
        TR("characterThemeColor"),
        TR("characterGender"),
        TR("characterTtsLanguage"),
    };

    const mano_rect_t rows[4] = {name_row, color_row, gender_row, tts_row};

    for (size_t index = 0U; index < 4U; ++index) {
        const char *label = labels[index];

        mano_screen_field_label(frame, rows[index], label,
                                label != NULL ? strlen(label) : 0U, 1.0F,
                                MANO_SCREEN_FIELD_CAPTION_SHIFT);
    }
}

static const char **option_pointers(const mano_label_list_t *list) {
    const char **options = calloc(list->count, sizeof(*options));

    if (options == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        options[index] = list->items[index];
    }

    return options;
}

static void on_gender_pick(int index, void *user) {
    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } *ctx = user;

    if (index < 0) {
        return;
    }

    ctx->entry->gender = (mano_gender_kind_t)index;
    ctx->view->gender_index = index;
    (void)mano_store_character_save(mano_game_data(ctx->game), ctx->entry);
}

void mano_character_edit_draw_gender_dropdown(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t control, mano_panel_block_t *covered) {
    mano_character_edit_sync_option_labels(view);
    const char **options = option_pointers(&view->gender_options);

    if (options == NULL) {
        return;
    }

    mano_dropdown_state_t state = {.open = view->gender_open,
                                   .has_selected = true,
                                   .selected = (size_t)view->gender_index};

    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } ctx = {game, view, entry};

    mano_form_dropdown_field(frame, mano_widget_key("dd-gender", 9), control,
                             options, view->gender_options.count, &state,
                             on_gender_pick, &ctx, true, 1.0F);

    (void)covered;
    view->gender_open = state.open;
    free(options);
}

static void on_tts_pick(int index, void *user) {
    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } *ctx = user;

    if (index < 0 || index >= (int)MANO_TTS_LANGUAGE_COUNT) {
        return;
    }

    ctx->entry->speech_language = (mano_tts_language_t)index;
    ctx->view->tts_index = index;
    (void)mano_store_character_save(mano_game_data(ctx->game), ctx->entry);
}

void mano_character_edit_draw_tts_and_terms(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t control,
    const mano_character_edit_metrics_t *metrics, mano_panel_block_t *covered) {
    (void)metrics;
    mano_character_edit_sync_option_labels(view);
    const char **options = option_pointers(&view->tts_options);

    if (options == NULL) {
        return;
    }

    mano_dropdown_state_t state = {.open = view->tts_open,
                                   .has_selected = true,
                                   .selected = (size_t)view->tts_index};

    struct {
        mano_game_t *game;
        mano_character_state_t *view;
        mano_character_t *entry;
    } ctx = {game, view, entry};

    mano_form_dropdown_field(frame,
                             mano_widget_key("dd-tts", sizeof("dd-tts") - 1U),
                             control, options, view->tts_options.count, &state,
                             on_tts_pick, &ctx, true, 1.0F);

    (void)covered;
    view->tts_open = state.open;
    free(options);

    const char *terms = TR("terms");

    const float terms_width = mano_screen_button_width(
        frame, terms, strlen(terms),
        (mano_button_metrics_t){.size = MANO_THEME_BODY_SIZE,
                                .padding = 12.0F,
                                .height = MANO_ROW_HEIGHT});

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("char-terms", 10),
            (mano_rect_t){.x = control.x,
                          .y = control.y + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP,
                          .w = terms_width,
                          .h = MANO_ROW_HEIGHT},
            terms, strlen(terms), NULL)) {
        (void)mano_text_list_clear(
            &mano_game_character_editor(game)->terms_snapshot);

        for (size_t index = 0U; index < entry->terms.count; ++index) {
            const mano_story_term_t *term = &entry->terms.items[index];

            (void)mano_text_list_push(
                &mano_game_character_editor(game)->terms_snapshot,
                term->source != NULL ? term->source : "",
                term->source != NULL ? strlen(term->source) : 0U);

            (void)mano_text_list_push(
                &mano_game_character_editor(game)->terms_snapshot,
                term->target != NULL ? term->target : "",
                term->target != NULL ? strlen(term->target) : 0U);
        }

        mano_game_character_editor(game)->terms_modal_open = true;
    }
}

void mano_character_edit_draw_name_and_color(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t name_control,
    mano_rect_t color_control, const mano_character_edit_metrics_t *metrics) {
    (void)metrics;

    const mano_text_input_result_t result = mano_screen_text_field(
        frame, mano_widget_key("char-name", 9), name_control, &view->name,
        MANO_NAME_CAPACITY - 1U, 1.0F, MANO_TEXT_CHARSET_ANY);

    if (result.submitted || !result.focused) {
        mano_character_edit_commit_name(game, view, entry);
    }

    mano_character_edit_draw_color_channels(game, frame, view, entry,
                                            color_control, color_control.y);
}
