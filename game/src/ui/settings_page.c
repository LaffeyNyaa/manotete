#include "manotete/game/ui/settings_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/tab_strip_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/panel_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/settings.h"
#include "manotete/game/ui/state_join.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_SETTINGS_TAB_COUNT 3U
#define MANO_SETTINGS_DISPLAY_MODES 2U

struct mano_settings_labels {
    char *language;
    mano_text_list_t display_modes;
    mano_text_list_t languages;
};

static struct mano_settings_labels *mano_settings_labels_instance(void) {
    static struct mano_settings_labels *cache = NULL;

    if (cache == NULL) {
        cache = calloc(1U, sizeof(*cache));
    }

    return cache;
}

static void mano_settings_text_list_clear(mano_text_list_t *list) {
    for (size_t i = 0U; i < list->count; ++i) {
        free(list->items[i]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool mano_settings_text_list_push(mano_text_list_t *list,
                                         const char *text, size_t size) {
    if (list->count == list->capacity) {
        const size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **grown = realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = next;
    }

    char *copy = mano_ui_text_duplicate(text, size);

    if (copy == NULL) {
        return false;
    }

    list->items[list->count++] = copy;
    return true;
}

static const struct mano_settings_labels *mano_settings_labels_refresh(void) {
    struct mano_settings_labels *cache = mano_settings_labels_instance();
    const mano_locale_t *locale = mano_locale_instance();
    const char *language = mano_locale_language(locale);

    if (cache->language != NULL && strcmp(cache->language, language) == 0) {
        return cache;
    }

    free(cache->language);
    cache->language = malloc(strlen(language) + 1U);

    if (cache->language == NULL) {
        return NULL;
    }

    memcpy(cache->language, language, strlen(language) + 1U);

    mano_settings_text_list_clear(&cache->display_modes);
    mano_settings_text_list_clear(&cache->languages);

    static const char *const mode_keys[MANO_SETTINGS_DISPLAY_MODES] = {
        "settingsFullscreen", "settingsWindowed"};

    for (size_t i = 0U; i < MANO_SETTINGS_DISPLAY_MODES; ++i) {
        const char *text =
            mano_locale_tr(locale, mode_keys[i], strlen(mode_keys[i]));

        if (text == NULL || !mano_settings_text_list_push(&cache->display_modes,
                                                          text, strlen(text))) {
            return NULL;
        }
    }

    const size_t count = mano_locale_language_count(locale);

    for (size_t i = 0U; i < count; ++i) {
        const mano_language_option_t *option =
            mano_locale_language_at(locale, i);

        if (option == NULL || option->name == NULL ||
            !mano_settings_text_list_push(&cache->languages, option->name,
                                          strlen(option->name))) {
            return NULL;
        }
    }

    return cache;
}

static const char *const *
mano_settings_list_items(const mano_text_list_t *list) {
    return (const char *const *)list->items;
}

static mano_frame_t *mano_settings_frame(const mano_game_t *game) {
    return mano_context_frame(mano_game_ui(game));
}

static mano_rect_t mano_settings_tab_row_box(const mano_frame_t *frame) {
    const mano_rect_t body = mano_screen_page_body(frame, 12.0F);

    return (mano_rect_t){
        .x = body.x, .y = body.y, .w = body.w, .h = MANO_SCREEN_HEADER_HEIGHT};
}

static mano_rect_t mano_settings_content_box(const mano_frame_t *frame) {
    const mano_rect_t row = mano_settings_tab_row_box(frame);
    const mano_rect_t body = mano_screen_page_body(frame, 12.0F);

    return (mano_rect_t){.x = row.x,
                         .y = mano_rect_bottom(row) + 28.0F,
                         .w = row.w,
                         .h = mano_rect_bottom(body) - mano_rect_bottom(row) -
                              28.0F};
}

static float mano_settings_tab_row_count(const mano_settings_state_t *state) {
    switch (state->tab) {
    case 1:
        return 2.0F;
    case 2:
        return 3.0F;
    default:
        return 1.0F;
    }
}

bool mano_settings_page_settled(const mano_settings_state_t *state) {
    return !state->has_pending_tab && state->tab_fade >= 1.0F;
}

static void mano_settings_draw_tabs(const mano_game_t *game,
                                    mano_settings_state_t *state,
                                    bool enabled) {
    mano_frame_t *frame = mano_settings_frame(game);
    const mano_locale_t *locale = mano_locale_instance();

    static const char *const keys[MANO_SETTINGS_TAB_COUNT] = {
        "tabVideo", "tabAudio", "menuSettings"};

    mano_tab_label_t labels[MANO_SETTINGS_TAB_COUNT];

    for (size_t i = 0U; i < MANO_SETTINGS_TAB_COUNT; ++i) {
        labels[i].text = mano_locale_tr(locale, keys[i], strlen(keys[i]));
        labels[i].size = labels[i].text == NULL ? 0U : strlen(labels[i].text);
    }

    const int shown = state->has_pending_tab ? state->pending_tab : state->tab;

    const int picked = mano_tab_strip_widget_tabs(
        mano_frame_tab_strips(frame),
        mano_widget_key("settings-tabs", sizeof("settings-tabs") - 1U),
        mano_settings_tab_row_box(frame), shown, labels,
        MANO_SETTINGS_TAB_COUNT, 0.0F);

    if (picked < 0 || picked == state->tab || !enabled) {
        return;
    }

    state->has_pending_tab = true;
    state->pending_tab = picked;
    state->display_dropdown.open = false;
    state->language_dropdown.open = false;

    mano_scroll_widget_reset(
        mano_frame_scrolling(frame),
        mano_widget_key("settings-page", sizeof("settings-page") - 1U));
}

static void mano_settings_advance_tab_fade(const mano_frame_t *frame,
                                           mano_settings_state_t *state) {
    const float step =
        mano_frame_metrics_dt(mano_frame_metrics_of(frame)) * 9.0F;

    if (state->has_pending_tab) {
        state->tab_fade = fmaxf(0.0F, state->tab_fade - step);

        if (state->tab_fade <= 0.0F) {
            state->tab = state->pending_tab;
            state->has_pending_tab = false;
        }
    } else if (state->tab_fade < 1.0F) {
        state->tab_fade = fminf(1.0F, state->tab_fade + step);
    }
}

static void mano_settings_display_pick(int index, void *user) {
    mano_game_t *game = user;
    mano_settings_t *settings = mano_game_settings(game);

    if (index == settings->display_mode) {
        return;
    }

    settings->display_mode = index;
    mano_game_apply_display_mode(game, index);
    mano_game_save_settings(game);
}

static void mano_settings_draw_video(const mano_game_t *game,
                                     mano_settings_state_t *state,
                                     mano_rect_t content,
                                     const mano_panel_block_t *panels) {
    mano_frame_t *frame = mano_settings_frame(game);

    const struct mano_settings_labels *cache = mano_settings_labels_refresh();

    const int display = mano_game_settings_const(game)->display_mode;
    const size_t count = cache == NULL ? 0U : cache->display_modes.count;

    mano_dropdown_state_sync(&state->display_dropdown,
                             state->display_dropdown.open, display, count);

    const char *label =
        mano_locale_tr(mano_locale_instance(), "settingsDisplayMode",
                       sizeof("settingsDisplayMode") - 1U);

    const mano_form_field_row_t field = {
        .area = content,
        .top = content.y + MANO_FORM_ROW_GAP,
        .share = {.value = 0.0F},
        .label = label,
        .label_size = label == NULL ? 0U : strlen(label),
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t row = mano_form_field_row_begin(frame, &field);

    const mano_dropdown_field_spec_t spec = {
        .id = mano_widget_key("settings-display-mode",
                              sizeof("settings-display-mode") - 1U),
        .value_box = row.control,
        .options = cache == NULL
                       ? NULL
                       : mano_settings_list_items(&cache->display_modes),
        .count = count,
        .state = &state->display_dropdown,
        .on_pick = mano_settings_display_pick,
        .pick_user = game,
        .covered = panels,
        .look = {.enabled = true, .opacity = 1.0F},
    };

    mano_dropdown_field_draw(frame, &spec);
}

static mano_text_result_t mano_settings_volume_label(const char *key,
                                                     float value) {
    const int percent = (int)lroundf(value * 100.0F);

    const char *localized =
        mano_locale_tr(mano_locale_instance(), key, strlen(key));

    return mano_locale_format(mano_locale_instance(), "settingsVolumeValue",
                              localized == NULL ? "" : localized, percent);
}

static void mano_settings_draw_audio(const mano_game_t *game,
                                     mano_rect_t content) {
    mano_frame_t *frame = mano_settings_frame(game);
    mano_settings_t *settings = mano_game_settings(game);

    const mano_text_result_t music = mano_settings_volume_label(
        "settingsMusicVolume", settings->music_volume);

    const mano_form_field_row_t music_field = {
        .area = content,
        .top = content.y + MANO_FORM_ROW_GAP,
        .share = {.value = 0.0F},
        .label = music.status == MANO_OK ? music.text : NULL,
        .label_size = music.status == MANO_OK ? strlen(music.text) : 0U,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t music_row =
        mano_form_field_row_begin(frame, &music_field);

    if (music.status == MANO_OK) {
        free(music.text);
    }

    if (mano_button_widget_slider(
            mano_frame_buttons(frame),
            mano_widget_key("settings-music-volume",
                            sizeof("settings-music-volume") - 1U),
            music_row.control, &settings->music_volume,
            (mano_slider_range_t){.minimum = 0.0F, .maximum = 1.0F})) {
        mano_audio_set_music_volume(mano_game_audio(game),
                                    settings->music_volume);

        mano_game_save_settings(game);
    }

    const mano_text_result_t voice = mano_settings_volume_label(
        "settingsVoiceVolume", settings->voice_volume);

    const mano_form_field_row_t voice_field = {
        .area = content,
        .top = mano_rect_bottom(music_row.control) + MANO_FORM_ROW_GAP,
        .share = {.value = 0.0F},
        .label = voice.status == MANO_OK ? voice.text : NULL,
        .label_size = voice.status == MANO_OK ? strlen(voice.text) : 0U,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t voice_row =
        mano_form_field_row_begin(frame, &voice_field);

    if (voice.status == MANO_OK) {
        free(voice.text);
    }

    if (mano_button_widget_slider(
            mano_frame_buttons(frame),
            mano_widget_key("settings-voice-volume",
                            sizeof("settings-voice-volume") - 1U),
            voice_row.control, &settings->voice_volume,
            (mano_slider_range_t){.minimum = 0.0F, .maximum = 1.0F})) {
        mano_audio_set_voice_volume(mano_game_audio(game),
                                    settings->voice_volume);

        mano_game_save_settings(game);
    }
}

typedef struct mano_settings_language_pick {
    mano_game_t *game;
} mano_settings_language_pick_t;

static void mano_settings_language_chosen(int index, void *user) {
    mano_settings_language_pick_t *pick = user;
    mano_locale_t *locale = mano_locale_instance();

    const mano_language_option_t *option =
        mano_locale_language_at(locale, (size_t)index);

    if (option == NULL || option->code == NULL) {
        return;
    }

    mano_settings_t *settings = mano_game_settings(pick->game);

    if (settings->language != NULL &&
        strcmp(settings->language, option->code) == 0) {
        return;
    }

    free(settings->language);
    settings->language = malloc(strlen(option->code) + 1U);

    if (settings->language == NULL) {
        return;
    }

    memcpy(settings->language, option->code, strlen(option->code) + 1U);

    mano_locale_set_language(locale, option->code, strlen(option->code));
    mano_game_apply_title(pick->game);
    mano_game_save_settings(pick->game);
    *mano_game_language_changed(pick->game) = true;
}

static mano_text_buffer_t *
mano_settings_nickname_text(const mano_game_t *game) {
    static mano_text_buffer_t *text = NULL;
    static char *bound_nickname = NULL;

    char *nickname = mano_game_nickname_buffer(game);

    if (text == NULL) {
        text = calloc(1U, sizeof(*text));
        bound_nickname = malloc(MANO_NAME_CAPACITY);

        if (text == NULL || bound_nickname == NULL) {
            return NULL;
        }
    }

    if (nickname != NULL && strcmp(bound_nickname, nickname) != 0 &&
        (text->data == NULL || text->size != strlen(nickname) ||
         strncmp(text->data, nickname, text->size) != 0)) {
        memcpy(bound_nickname, nickname, strlen(nickname) + 1U);
        mano_text_buffer_assign(text, nickname, strlen(nickname));
    }

    return text;
}

static void mano_settings_draw_game(mano_game_t *game,
                                    mano_settings_state_t *state,
                                    mano_rect_t content,
                                    const mano_panel_block_t *panels) {
    mano_frame_t *frame = mano_settings_frame(game);
    const mano_locale_t *locale = mano_locale_instance();
    const struct mano_settings_labels *cache = mano_settings_labels_refresh();
    mano_settings_t *settings = mano_game_settings(game);

    const char *name_label = mano_locale_tr(locale, "settingsPlayerName",
                                            sizeof("settingsPlayerName") - 1U);

    const mano_form_field_row_t nickname_field = {
        .area = content,
        .top = content.y + MANO_FORM_ROW_GAP,
        .share = {.value = 0.0F},
        .label = name_label,
        .label_size = name_label == NULL ? 0U : strlen(name_label),
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t nickname =
        mano_form_field_row_begin(frame, &nickname_field);

    mano_text_buffer_t *nickname_text = mano_settings_nickname_text(game);

    if (nickname_text != NULL) {
        const mano_text_input_result_t input = mano_screen_text_field(
            frame,
            mano_widget_key("settings-nickname",
                            sizeof("settings-nickname") - 1U),
            nickname.control, nickname_text, MANO_NAME_CAPACITY - 1U, 1.0F,
            MANO_TEXT_CHARSET_ANY);

        if (input.changed) {
            char *buffer = mano_game_nickname_buffer(game);

            if (buffer != NULL) {
                mano_screen_store_text(buffer, MANO_NAME_CAPACITY,
                                       nickname_text->data,
                                       nickname_text->size);
            }
        }
    }

    const float fps_top =
        mano_rect_bottom(nickname.control) + MANO_FORM_ROW_GAP;

    const char *fps_label = mano_locale_tr(locale, "settingsShowFps",
                                           sizeof("settingsShowFps") - 1U);

    const mano_form_check_row_t fps = {
        .area = content,
        .top = fps_top,
        .share = {.value = 0.0F},
        .id = mano_widget_key("settings-fps", sizeof("settings-fps") - 1U),
        .label = fps_label,
        .label_size = fps_label == NULL ? 0U : strlen(fps_label),
        .value = settings->show_fps,
        .enabled = true,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    if (mano_form_check_row(frame, &fps)) {
        settings->show_fps = !settings->show_fps;
        mano_game_save_settings(game);
    }

    const float language_top = fps_top + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

    const size_t language_count = mano_locale_language_count(locale);
    size_t selected = 0U;

    for (size_t i = 0U; i < language_count; ++i) {
        const mano_language_option_t *option =
            mano_locale_language_at(locale, i);

        if (option != NULL && option->code != NULL &&
            settings->language != NULL &&
            strcmp(option->code, settings->language) == 0) {
            selected = i;
            break;
        }
    }

    const size_t language_options = cache == NULL ? 0U : cache->languages.count;

    mano_dropdown_state_sync(&state->language_dropdown,
                             state->language_dropdown.open, (int)selected,
                             language_options);

    const char *lang_label = mano_locale_tr(locale, "settingsLanguage",
                                            sizeof("settingsLanguage") - 1U);

    const mano_form_field_row_t language_field = {
        .area = content,
        .top = language_top,
        .share = {.value = 0.0F},
        .label = lang_label,
        .label_size = lang_label == NULL ? 0U : strlen(lang_label),
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t language =
        mano_form_field_row_begin(frame, &language_field);

    mano_settings_language_pick_t pick = {.game = game};

    const mano_dropdown_field_spec_t language_spec = {
        .id = mano_widget_key("settings-language",
                              sizeof("settings-language") - 1U),
        .value_box = language.control,
        .options =
            cache == NULL ? NULL : mano_settings_list_items(&cache->languages),
        .count = language_options,
        .state = &state->language_dropdown,
        .on_pick = mano_settings_language_chosen,
        .pick_user = &pick,
        .covered = panels,
        .look = {.enabled = true, .opacity = 1.0F},
    };

    mano_dropdown_field_draw(frame, &language_spec);
}

void mano_settings_page_draw(const mano_game_t *game,
                             mano_settings_state_t *state, bool settled) {
    mano_frame_t *frame = mano_settings_frame(game);

    mano_settings_advance_tab_fade(frame, state);
    mano_settings_draw_tabs(game, state, settled);

    mano_input_block_t *page_lock =
        settled ? NULL : mano_input_block_create(frame);

    const mano_rect_t content = mano_settings_content_box(frame);
    mano_panel_block_t *panels = mano_panel_block_create(frame);

    const float rows = mano_settings_tab_row_count(state);
    const float page_height = rows * (MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP);

    const mano_widget_id_t scroll_id =
        mano_widget_key("settings-page", sizeof("settings-page") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, content, page_height);

    const mano_rect_t page = {
        .x = content.x,
        .y = content.y - offset,
        .w = mano_scroll_content_width(content, page_height),
        .h = content.h,
    };

    switch (state->tab) {
    case 1:
        mano_settings_draw_audio(game, page);
        break;
    case 2:
        mano_settings_draw_game(game, state, page, panels);
        break;
    default:
        mano_settings_draw_video(game, state, page, panels);
        break;
    }

    mano_scroll_widget_area_end(
        mano_frame_scrolling(frame), scroll_id, content,
        (mano_scroll_view_t){.content_height = page_height, .offset = offset},
        1.0F);

    mano_panel_block_destroy(panels);
    mano_input_block_destroy(page_lock);

    if (state->tab_fade < 1.0F) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), content,
            mano_color_with_alpha(
                mano_theme_backdrop,
                (uint8_t)((1.0F - state->tab_fade) * 255.0F)));
    }
}
