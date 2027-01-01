#include "manotete/game/ui/script_voice_panel_view.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_voice_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_voice_panel.h"
#include "manotete/game/ui/script_work_host.h"

typedef struct mano_script_voice_online_fit {
    int label_size;
    int caption_size;
    float label_width;
    float caption_width;
} mano_script_voice_online_fit_t;

typedef struct mano_script_voice_button_fit {
    int size;
    float width;
} mano_script_voice_button_fit_t;

static mano_script_voice_online_fit_t
mano_script_voice_fit_online_row(const mano_frame_t *frame, const char *label,
                                 const char *caption, float width,
                                 float alpha) {
    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    for (int size = 15; size >= 11; --size) {
        const int caption_size = size - 2 > 11 ? size - 2 : 11;

        const mano_text_style_t label_style = mano_make_text_style(
            size, mano_color_scaled_alpha(mano_theme_body_text, alpha),
            MANO_TEXT_ALIGN_RIGHT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
            MANO_FONT_FACE_BODY);

        const mano_text_style_t caption_style = mano_make_text_style(
            caption_size, mano_color_scaled_alpha(mano_theme_secondary, alpha),
            MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
            MANO_FONT_FACE_BODY);

        const float label_width = mano_text_engine_measure(
            engine, label, strlen(label), &label_style);

        const float caption_width = mano_text_engine_measure(
            engine, caption, strlen(caption), &caption_style);

        if (MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE + 16.0F + label_width +
                caption_width <=
            width) {
            const mano_script_voice_online_fit_t fit = {
                size,
                caption_size,
                label_width,
                caption_width,
            };

            return fit;
        }
    }

    const mano_text_style_t label_style = mano_make_text_style(
        11, mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_RIGHT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
        MANO_FONT_FACE_BODY);

    const mano_text_style_t caption_style = mano_make_text_style(
        11, mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
        MANO_FONT_FACE_BODY);

    const mano_script_voice_online_fit_t fit = {
        11,
        11,
        mano_text_engine_measure(engine, label, strlen(label), &label_style),
        mano_text_engine_measure(engine, caption, strlen(caption),
                                 &caption_style),
    };

    return fit;
}

static mano_script_voice_button_fit_t
mano_script_voice_fit_config_button(const mano_frame_t *frame,
                                    const char *label, float width) {
    for (int size = 16; size > 11; --size) {
        const float measured = mano_screen_button_width(
            frame, label, strlen(label),
            (mano_button_metrics_t){size, 8.0F, MANO_ROW_HEIGHT});

        if (measured <= width) {
            const mano_script_voice_button_fit_t fit = {size, measured};
            return fit;
        }
    }

    const mano_script_voice_button_fit_t fit = {
        11,
        width < mano_screen_button_width(
                    frame, label, strlen(label),
                    (mano_button_metrics_t){11, 8.0F, MANO_ROW_HEIGHT})
            ? width
            : mano_screen_button_width(
                  frame, label, strlen(label),
                  (mano_button_metrics_t){11, 8.0F, MANO_ROW_HEIGHT}),
    };

    return fit;
}

static void mano_script_voice_draw_online_row(
    const mano_frame_t *frame, const mano_game_t *game, float alpha,
    const mano_script_state_t *state, mano_rect_t content, float top,
    mano_online_config_dialog_t dialog, const char *label,
    mano_widget_id_t check_id, mano_widget_id_t config_id,
    mano_script_voice_button_fit_t config, const char *config_label) {
    const char *caption = mano_script_tr("scriptVoiceOnline");

    const mano_script_voice_online_fit_t fit = mano_script_voice_fit_online_row(
        frame, label, caption, content.w, alpha);

    const mano_rect_t check_box = {
        content.x,
        top,
        MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
        MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
    };

    const bool checked = mano_online_api_online_checked(game, dialog);
    const bool enabled = mano_online_api_online_switch_enabled(game, dialog);

    // The caption and label share the checkbox's row band, so the whole line
    // toggles it like a shared check row while the square keeps its size.
    const mano_rect_t row_box = {
        content.x,
        top,
        content.w,
        MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
    };

    if (mano_button_widget_checkbox_in(mano_frame_buttons(frame), check_id,
                                       check_box, row_box, checked, enabled,
                                       alpha) != checked) {
        mano_lobby_host_toggle_online(mano_game_lobby_ui(game), dialog);
    }

    const mano_text_style_t caption_style = mano_make_text_style(
        fit.caption_size, mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
        MANO_FONT_FACE_BODY);

    const mano_rect_t caption_box = {
        mano_rect_right(check_box) + 8.0F,
        top,
        fit.caption_width,
        MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), caption_box,
                                   caption, strlen(caption), &caption_style);

    const mano_text_style_t label_style = mano_make_text_style(
        fit.label_size, mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_RIGHT, MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
        MANO_FONT_FACE_BODY);

    const mano_rect_t label_box = {
        mano_rect_right(content) - fit.label_width,
        top,
        fit.label_width,
        MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), label_box, label,
                                   strlen(label), &label_style);

    const mano_rect_t config_box = {
        mano_rect_right(content) - config.width,
        top + MANO_SCRIPT_VOICE_ONLINE_CHECK_SIZE + 6.0F,
        config.width,
        MANO_ROW_HEIGHT,
    };

    const mano_script_chrome_look_t look = {false, false, checked, config.size};

    if (mano_script_edit_chrome_button(frame, config_id, config_box,
                                       config_label, strlen(config_label),
                                       alpha, look)) {
        mano_lobby_host_open_config(mano_game_lobby_ui(game),
                                    mano_script_state_online_api(state),
                                    dialog);
    }
}

mano_script_voice_panel_view_bands_t
mano_script_voice_panel_view_bands(const mano_game_t *game) {
    const mano_script_voice_panel_view_bands_t bands = {
        MANO_SCRIPT_EDIT_SECTION_MARGIN_TOP +
            MANO_SCRIPT_EDIT_SECTION_LINE_HEIGHT +
            MANO_SCRIPT_EDIT_SECTION_MARGIN_BOTTOM,
        MANO_SCRIPT_VOICE_ONLINE_ROW_HEIGHT * 2.0F,
        MANO_SCRIPT_VOICE_LANGUAGE_BAND_HEIGHT,
        mano_script_voice_panel_tone_supported(game)
            ? MANO_ROW_HEIGHT + MANO_SCRIPT_VOICE_TONE_ROW_GAP
            : 0.0F,
        MANO_SCRIPT_VOICE_BUTTON_STEP * MANO_SCRIPT_VOICE_BUTTON_ROWS,
        mano_script_edit_voice_actions_height(),
    };

    return bands;
}

float mano_script_voice_panel_view_content_height(
    mano_script_voice_panel_view_bands_t bands) {
    return (MANO_SCRIPT_EDIT_PANEL_PADDING_Y * 2.0F) + bands.header +
           bands.online + bands.language + bands.tone + bands.buttons +
           bands.actions;
}

const char *
mano_script_voice_panel_view_speaker_language(const mano_game_t *game,
                                              const mano_script_line_t *line) {
    const char *none = mano_script_tr("scriptNone");

    if (line == NULL) {
        return none;
    }

    const mano_character_t *character =
        mano_script_voice_speaker_character(game, line);

    if (character == NULL) {
        return none;
    }

    const char *label = mano_tts_label(character->speech_language);
    return label != NULL && label[0] != '\0' ? label : none;
}

void mano_script_voice_panel_view_draw_online_rows(
    const mano_frame_t *frame, const mano_game_t *game, float alpha,
    const mano_script_state_t *state, mano_rect_t content, float top) {
    const char *config_label = mano_script_tr("roomConfigureOnlineApi");

    const mano_script_voice_button_fit_t config =
        mano_script_voice_fit_config_button(frame, config_label, content.w);

    mano_script_voice_draw_online_row(
        frame, game, alpha, state, content, top, MANO_ONLINE_CONFIG_DIALOG_MT,
        mano_script_tr("roomOnlineMtModel"),
        mano_widget_key("voice-online-mt", sizeof("voice-online-mt") - 1U),
        mano_widget_key("voice-config-online-mt", 22), config, config_label);

    mano_script_voice_draw_online_row(
        frame, game, alpha, state, content,
        top + MANO_SCRIPT_VOICE_ONLINE_ROW_HEIGHT,
        MANO_ONLINE_CONFIG_DIALOG_TTS, mano_script_tr("roomOnlineTtsModel"),
        mano_widget_key("voice-online-tts", sizeof("voice-online-tts") - 1U),
        mano_widget_key("voice-config-online-tts", 23), config, config_label);
}

static const mano_text_list_t *mano_script_voice_panel_view_cached_tone_options(
    const mano_script_state_t *state) {
    const int count = mano_script_voice_panel_tone_count();
    const char *language = mano_locale_language(mano_locale_instance());

    uint64_t key =
        mano_hash_fnv1a_bytes(language, language != NULL ? strlen(language) : 0,
                              MANO_HASH_FNV1A_OFFSET);

    for (int i = 0; i < count; ++i) {
        const char *label = mano_tts_tone_label((mano_tts_tone_t)i);

        key = mano_hash_fnv1a_bytes(label, label != NULL ? strlen(label) : 0,
                                    key);
    }

    mano_text_list_t *options = mano_script_state_tone_options(state);

    if (mano_script_state_tone_options_key(state) != key) {
        mano_text_list_clear(options);

        for (int i = 0; i < count; ++i) {
            const char *label = mano_tts_tone_label((mano_tts_tone_t)i);

            (void)mano_text_list_push(options, label,
                                      label != NULL ? strlen(label) : 0);
        }

        mano_script_state_set_tone_options_key(state, key);
    }

    return options;
}

static void mano_script_voice_panel_view_tone_pick(int index, void *user) {
    mano_game_t *game = user;

    mano_script_line_t *line =
        mano_script_editor_host_selected_line(mano_game_script_ui(game));

    if (line == NULL || index < 0 ||
        index >= mano_script_voice_panel_tone_count()) {
        return;
    }

    line->tone = (mano_tts_tone_t)index;
    mano_script_editor_host_save_script(mano_game_script_ui(game));
}

void mano_script_voice_panel_view_draw_tone_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float top, float alpha) {
    const float dropdown_x = content.x + MANO_SCRIPT_VOICE_TONE_LABEL_COLUMN +
                             MANO_SCRIPT_VOICE_TONE_LABEL_GAP;

    const mano_rect_t value_box = {
        dropdown_x,
        top,
        mano_rect_right(content) - dropdown_x,
        MANO_ROW_HEIGHT,
    };

    const char *label = mano_script_tr("scriptToneLabel");

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_rect_t label_box = {
        content.x,
        top,
        MANO_SCRIPT_VOICE_TONE_LABEL_COLUMN,
        MANO_ROW_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), label_box, label,
                                   strlen(label), &style);

    int selected = 0;

    if (line != NULL && (int)line->tone >= 0 &&
        (int)line->tone < mano_script_voice_panel_tone_count()) {
        selected = (int)line->tone;
    }

    const mano_script_dropdown_clip_t clip = {view, value_box};
    bool *tone_open = mano_script_state_tone_open_ref(state);
    mano_rect_t *dropdown_area = mano_script_state_dropdown_area_ref(state);
    mano_script_edit_chrome_close_scrolled_dropdown(&clip, tone_open);
    const bool was = *tone_open;

    const mano_script_dropdown_insets_t insets = {
        10.0F,
        26.0F,
        MANO_SCRIPT_VOICE_TONE_ARROW_MARGIN,
    };

    mano_script_edit_chrome_dropdown(
        frame, mano_widget_key("voice-tone", 10), value_box,
        mano_script_voice_panel_view_cached_tone_options(state), selected,
        tone_open, alpha, mano_script_voice_panel_view_tone_pick, game,
        line != NULL, true, insets, dropdown_area);

    if (!was && *tone_open) {
        (void)mano_script_edit_close_dropdowns(state, tone_open);
    }
}

void mano_script_voice_panel_view_draw_voice_buttons(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float top, float alpha) {
    const bool busy = mano_script_state_voice_busy(state);
    const bool has_line = line != NULL;

    const mano_script_voice_line_target_t target = {
        mano_script_state_scene_index(state),
        mano_script_state_line_index(state),
    };

    const bool can_generate =
        has_line && !busy && mano_script_voice_generatable(game, target);

    const char *generate = mano_script_tr("scriptVoiceGenerate");
    const mano_rect_t button = {content.x, top, content.w, MANO_ROW_HEIGHT};

    if (mano_script_edit_chrome_button(
            frame,
            mano_widget_key("voice-generate", sizeof("voice-generate") - 1U),
            button, generate, strlen(generate), alpha,
            (mano_script_chrome_look_t){false, false, can_generate, 0}) &&
        has_line) {
        mano_script_work_host_generate(mano_game_script_work_ui(game), target);
    }

    top += MANO_SCRIPT_VOICE_BUTTON_STEP;

    const char *generate_all = mano_script_tr("scriptVoiceGenerateAll");

    const bool can_generate_all =
        !busy && mano_script_voice_any_generatable(game);

    if (mano_script_edit_chrome_button(
            frame,
            mano_widget_key("voice-generate-all",
                            sizeof("voice-generate-all") - 1U),
            button, generate_all, strlen(generate_all), alpha,
            (mano_script_chrome_look_t){false, false, can_generate_all, 0})) {
        mano_script_work_host_generate_all(mano_game_script_work_ui(game));
    }

    top += MANO_SCRIPT_VOICE_BUTTON_STEP;

    const char *import = mano_script_tr("scriptVoiceImport");

    const bool can_import =
        has_line && !busy && line->voice == NULL && !line->voice_ready;

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("voice-import", sizeof("voice-import") - 1U),
            button, import, strlen(import), alpha,
            (mano_script_chrome_look_t){false, false, can_import, 0})) {
        mano_dialog_host_open_dialog(mano_game_dialogs(game),
                                     MANO_DIALOG_KIND_SCRIPT_VOICE,
                                     "filterAudio", 11, "wav;mp3;ogg", 11);
    }

    top += MANO_SCRIPT_VOICE_BUTTON_STEP;

    const char *remove = mano_script_tr("scriptVoiceDelete");

    const bool can_remove = has_line && !busy && line->voice_ready &&
                            line->voice != NULL && line->voice[0] != '\0';

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("voice-delete", sizeof("voice-delete") - 1U),
            button, remove, strlen(remove), alpha,
            (mano_script_chrome_look_t){false, false, can_remove, 0})) {
        mano_script_work_host_remove(mano_game_script_work_ui(game), target);
    }

    top += MANO_SCRIPT_VOICE_BUTTON_STEP;

    mano_script_editor_host_draw_voice_actions(
        mano_game_script_ui(game), frame, state, alpha, content, top, line);
}
