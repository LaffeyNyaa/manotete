#include "manotete/game/ui/script_props_column.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_edit_text_area.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_PROP_ROW_GAP 6.0F
#define MANO_SCRIPT_PROP_ROWS 3.0F
#define MANO_SCRIPT_PROPS_MARGIN_BOTTOM 8.0F
#define MANO_SCRIPT_PROP_TEXT_LABEL_HEIGHT 22.0F
#define MANO_SCRIPT_PROP_TEXT_LABEL_GAP 5.0F
#define MANO_SCRIPT_PROP_TEXT_AREA_HEIGHT 96.0F

static mano_script_props_row_t mano_script_props_row_boxes(mano_rect_t content,
                                                           float y) {
    const float dropdown_x = content.x + 64.0F;

    const mano_script_props_row_t row = {
        {content.x, y, MANO_SCRIPT_EDIT_LABEL_COLUMN, MANO_ROW_HEIGHT},
        {dropdown_x, y, mano_rect_right(content) - dropdown_x, MANO_ROW_HEIGHT},
    };

    return row;
}

static void mano_script_props_set_text(char **dest, const char *text,
                                       size_t size) {
    char *copy = mano_script_strdup(text, size);

    if (copy == NULL) {
        return;
    }

    free(*dest);
    *dest = copy;
}

static uint64_t mano_script_props_language_key(void) {
    const char *language = mano_locale_language(mano_locale_instance());

    return mano_hash_fnv1a_bytes(language,
                                 language != NULL ? strlen(language) : 0,
                                 MANO_HASH_FNV1A_OFFSET);
}

float mano_script_props_column_left_content_height(const mano_game_t *game) {
    const mano_script_line_t *line =
        mano_script_editor_host_selected_line(mano_game_script_ui(game));

    const size_t actors = line != NULL ? line->actors.count : 0;

    return MANO_SCRIPT_PROPS_MARGIN_TOP +
           (MANO_SCRIPT_PROP_ROWS * MANO_ROW_HEIGHT) +
           ((MANO_SCRIPT_PROP_ROWS - 1.0F) * MANO_SCRIPT_PROP_ROW_GAP) +
           MANO_SCRIPT_PROPS_MARGIN_BOTTOM +
           MANO_SCRIPT_PROP_TEXT_LABEL_HEIGHT +
           MANO_SCRIPT_PROP_TEXT_LABEL_GAP + MANO_SCRIPT_PROP_TEXT_AREA_HEIGHT +
           MANO_SCRIPT_PROPS_MARGIN_BOTTOM +
           MANO_SCRIPT_EDIT_SECTION_MARGIN_TOP +
           MANO_SCRIPT_EDIT_SECTION_LINE_HEIGHT +
           MANO_SCRIPT_EDIT_SECTION_MARGIN_BOTTOM +
           ((float)actors * mano_script_edit_actor_card_band_height());
}

const mano_text_list_t *
mano_script_props_column_cached_music_options(const mano_script_state_t *state,
                                              const mano_game_t *game) {
    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    const char *none = mano_script_tr("scriptMusicNone");
    uint64_t key = mano_script_props_language_key();
    key = mano_hash_fnv1a_bytes(none, strlen(none), key);

    if (map != NULL) {
        key = mano_hash_fnv1a_bytes(map->id,
                                    map->id != NULL ? strlen(map->id) : 0, key);

        for (size_t i = 0; i < mano_map_music_count(map); ++i) {
            const mano_music_track_t *track = mano_map_music_const_at(map, i);

            if (track == NULL) {
                continue;
            }

            key = mano_hash_fnv1a_bytes(
                track->id, track->id != NULL ? strlen(track->id) : 0, key);

            key = mano_hash_fnv1a_bytes(
                track->name, track->name != NULL ? strlen(track->name) : 0,
                key);
        }
    }

    mano_text_list_t *options = mano_script_state_music_options(state);

    if (mano_script_state_music_options_key(state) != key) {
        mano_text_list_clear(options);
        (void)mano_text_list_push(options, none, strlen(none));

        if (map != NULL) {
            for (size_t i = 0; i < mano_map_music_count(map); ++i) {
                const mano_music_track_t *track =
                    mano_map_music_const_at(map, i);

                if (track != NULL && track->name != NULL) {
                    (void)mano_text_list_push(options, track->name,
                                              strlen(track->name));
                }
            }
        }

        mano_script_state_set_music_options_key(state, key);
    }

    return options;
}

int mano_script_props_column_music_selected(const mano_game_t *game,
                                            const mano_script_line_t *line) {
    if (line == NULL || line->music_id == NULL) {
        return 0;
    }

    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    if (map == NULL) {
        return 0;
    }

    size_t index = 0;

    return mano_map_music_index(map, line->music_id, strlen(line->music_id),
                                &index)
               ? (int)index + 1
               : 0;
}

const mano_text_list_t *
mano_script_props_column_cached_scene_options(const mano_script_state_t *state,
                                              const mano_game_t *game) {
    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    const char *empty = mano_script_tr("scriptSceneEmpty");
    uint64_t key = mano_script_props_language_key();
    key = mano_hash_fnv1a_bytes(empty, strlen(empty), key);

    if (map != NULL) {
        key = mano_hash_fnv1a_bytes(map->id,
                                    map->id != NULL ? strlen(map->id) : 0, key);

        for (size_t i = 0; i < mano_map_scene_count(map); ++i) {
            const mano_scene_t *scene = mano_map_scene_const_at(map, i);

            if (scene != NULL) {
                key = mano_hash_fnv1a_bytes(
                    scene->name, scene->name != NULL ? strlen(scene->name) : 0,
                    key);
            }
        }
    }

    mano_text_list_t *options = mano_script_state_scene_options(state);

    if (mano_script_state_scene_options_key(state) != key) {
        mano_text_list_clear(options);

        if (map == NULL || mano_map_scene_count(map) == 0) {
            (void)mano_text_list_push(options, empty, strlen(empty));
        } else {
            for (size_t i = 0; i < mano_map_scene_count(map); ++i) {
                const mano_scene_t *scene = mano_map_scene_const_at(map, i);

                if (scene != NULL && scene->name != NULL) {
                    (void)mano_text_list_push(options, scene->name,
                                              strlen(scene->name));
                }
            }
        }

        mano_script_state_set_scene_options_key(state, key);
    }

    return options;
}

int mano_script_props_column_scene_selected(const mano_game_t *game) {
    const mano_script_scene_entry_t *scene =
        mano_script_editor_host_selected_scene(mano_game_script_ui(game));

    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    if (scene == NULL || map == NULL || !scene->has_map_scene ||
        scene->map_scene < 0 ||
        (size_t)scene->map_scene >= mano_map_scene_count(map)) {
        return 0;
    }

    return scene->map_scene;
}

const mano_text_list_t *mano_script_props_column_cached_speaker_options(
    const mano_script_state_t *state, const mano_game_t *game) {
    const char *first = mano_script_tr("scriptNone");

    mano_script_character_choice_list_t choices =
        mano_script_editor_host_character_choices(mano_game_script_ui(game));

    const uint64_t key =
        mano_script_edit_character_list_key(first, strlen(first), &choices);

    mano_text_list_t *options = mano_script_state_speaker_options(state);

    if (mano_script_state_speaker_options_key(state) != key) {
        mano_text_list_t rebuilt = mano_script_edit_character_list_options(
            first, strlen(first), &choices);

        mano_text_list_clear(options);

        for (size_t i = 0; i < rebuilt.count; ++i) {
            (void)mano_text_list_push(options, rebuilt.items[i],
                                      strlen(rebuilt.items[i]));
        }

        mano_text_list_destroy(&rebuilt);
        mano_script_state_set_speaker_options_key(state, key);
    }

    mano_script_character_choice_list_destroy(&choices);
    return options;
}

int mano_script_props_column_speaker_selected(const mano_game_t *game,
                                              const mano_script_line_t *line) {
    if (line == NULL || line->speaker == NULL || line->speaker[0] == '\0') {
        return 0;
    }

    mano_script_character_choice_list_t choices =
        mano_script_editor_host_character_choices(mano_game_script_ui(game));

    int found = 0;

    for (size_t i = 0; i < choices.count; ++i) {
        if (strcmp(choices.items[i].id, line->speaker) == 0) {
            found = (int)i + 1;
            break;
        }
    }

    mano_script_character_choice_list_destroy(&choices);
    return found;
}

typedef struct mano_script_props_pick_context {
    mano_game_t *game;
    mano_script_state_t *state;
} mano_script_props_pick_context_t;

static void mano_script_props_music_pick(int index, void *user) {
    const mano_script_props_pick_context_t *context = user;
    const mano_script_editor_host_t *host = mano_game_script_ui(context->game);
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);
    const mano_map_t *map = mano_script_editor_host_bound_map(host);

    if (line == NULL || map == NULL) {
        return;
    }

    const mano_music_track_t *track = NULL;

    if (index > 0 && (size_t)index <= mano_map_music_count(map)) {
        track = mano_map_music_const_at(map, (size_t)index - 1U);
    }

    mano_script_props_set_text(
        &line->music_id, track != NULL && track->id != NULL ? track->id : "",
        track != NULL && track->id != NULL ? strlen(track->id) : 0);

    mano_script_editor_host_save_script(host);
    mano_script_editor_host_play_line_music(host, context->state, map, line);
}

static void mano_script_props_scene_pick(int index, void *user) {
    const mano_script_props_pick_context_t *context = user;
    const mano_script_editor_host_t *host = mano_game_script_ui(context->game);

    mano_script_scene_entry_t *entry =
        mano_script_editor_host_selected_scene(host);

    if (entry == NULL) {
        return;
    }

    const bool has_scene =
        index >= 0 &&
        (size_t)index <
            mano_map_scene_count(mano_script_editor_host_bound_map(host));

    entry->has_map_scene = has_scene;
    entry->map_scene = has_scene ? index : 0;

    entry->indoor_echo =
        mano_map_scene_echo(mano_script_editor_host_bound_map(host),
                            entry->has_map_scene, entry->map_scene);

    mano_script_editor_host_save_script(host);
}

static void mano_script_props_speaker_pick(int index, void *user) {
    const mano_script_props_pick_context_t *context = user;
    const mano_script_editor_host_t *host = mano_game_script_ui(context->game);
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);

    if (line == NULL) {
        return;
    }

    mano_script_character_choice_list_t choices =
        mano_script_editor_host_character_choices(host);

    const char *id = "";

    if (index > 0 && (size_t)index <= choices.count) {
        id = choices.items[(size_t)index - 1U].id;
    }

    mano_script_props_set_text(&line->speaker, id, id != NULL ? strlen(id) : 0);
    mano_script_character_choice_list_destroy(&choices);
    mano_script_editor_host_save_script(host);
}

static const mano_script_dropdown_insets_t mano_script_props_dropdown_insets = {
    10.0F,
    26.0F,
    MANO_SCRIPT_EDIT_ARROW_MARGIN_TIGHT,
};

void mano_script_props_column_draw_music_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float y, const mano_text_style_t *label_style,
    float alpha) {
    const mano_script_props_row_t row = mano_script_props_row_boxes(content, y);
    const char *label = mano_script_tr("scriptMusicLabel");

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), row.label, label,
                                   strlen(label), label_style);

    const mano_script_dropdown_clip_t clip = {
        view,
        row.box,
    };

    bool *music_open = mano_script_state_music_open_ref(state);
    mano_rect_t *dropdown_area = mano_script_state_dropdown_area_ref(state);
    mano_script_edit_chrome_close_scrolled_dropdown(&clip, music_open);
    const bool was = *music_open;
    const mano_script_props_pick_context_t context = {game, state};

    mano_script_edit_chrome_dropdown(
        frame, mano_widget_key("script-music", 12U), row.box,
        mano_script_props_column_cached_music_options(state, game),
        mano_script_props_column_music_selected(game, line), music_open, alpha,
        mano_script_props_music_pick, (void *)&context, true, true,
        mano_script_props_dropdown_insets, dropdown_area);

    if (!was && *music_open) {
        (void)mano_script_edit_close_dropdowns(state, music_open);
    }
}

void mano_script_props_column_draw_scene_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, mano_rect_t content, float y,
    const mano_text_style_t *label_style, float alpha) {
    const mano_script_props_row_t row = mano_script_props_row_boxes(content, y);
    const char *label = mano_script_tr("scriptSceneLabel");

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), row.label, label,
                                   strlen(label), label_style);

    const mano_script_dropdown_clip_t clip = {
        view,
        row.box,
    };

    bool *scene_open = mano_script_state_scene_open_ref(state);
    mano_rect_t *dropdown_area = mano_script_state_dropdown_area_ref(state);
    mano_script_edit_chrome_close_scrolled_dropdown(&clip, scene_open);
    const bool was = *scene_open;

    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    const bool scene_pickable = map != NULL && mano_map_scene_count(map) > 0;
    const mano_script_props_pick_context_t context = {game, state};

    mano_script_edit_chrome_dropdown(
        frame, mano_widget_key("script-scene", 12U), row.box,
        mano_script_props_column_cached_scene_options(state, game),
        mano_script_props_column_scene_selected(game), scene_open, alpha,
        mano_script_props_scene_pick, (void *)&context, scene_pickable, true,
        mano_script_props_dropdown_insets, dropdown_area);

    if (!was && *scene_open) {
        (void)mano_script_edit_close_dropdowns(state, scene_open);
    }
}

void mano_script_props_column_draw_speaker_row(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t view,
    const mano_script_state_t *state, const mano_script_line_t *line,
    mano_rect_t content, float y, const mano_text_style_t *label_style,
    float alpha) {
    const mano_script_props_row_t row = mano_script_props_row_boxes(content, y);
    const char *label = mano_script_tr("scriptSpeakerLabel");

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), row.label, label,
                                   strlen(label), label_style);

    const mano_script_dropdown_clip_t clip = {
        view,
        row.box,
    };

    bool *speaker_open = mano_script_state_speaker_open_ref(state);
    mano_rect_t *dropdown_area = mano_script_state_dropdown_area_ref(state);
    mano_script_edit_chrome_close_scrolled_dropdown(&clip, speaker_open);
    const bool was = *speaker_open;
    const mano_script_props_pick_context_t context = {game, state};

    mano_script_edit_chrome_dropdown(
        frame, mano_widget_key("script-speaker", sizeof("script-speaker") - 1U),
        row.box, mano_script_props_column_cached_speaker_options(state, game),
        mano_script_props_column_speaker_selected(game, line), speaker_open,
        alpha, mano_script_props_speaker_pick, (void *)&context, true, true,
        mano_script_props_dropdown_insets, dropdown_area);

    if (!was && *speaker_open) {
        (void)mano_script_edit_close_dropdowns(state, speaker_open);
    }
}

void mano_script_props_column_draw_dialogue_text_row(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    float alpha, mano_rect_t content, float *y) {
    const char *label = mano_script_tr("scriptDialogueText");

    const mano_text_style_t label_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_PROP_TEXT_LABEL_HEIGHT,
        MANO_FONT_FACE_BODY);

    const mano_rect_t label_box = {
        content.x,
        *y,
        content.w,
        MANO_SCRIPT_PROP_TEXT_LABEL_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), label_box, label,
                                   strlen(label), &label_style);

    *y += MANO_SCRIPT_PROP_TEXT_LABEL_HEIGHT + MANO_SCRIPT_PROP_TEXT_LABEL_GAP;

    const mano_rect_t area = {
        content.x,
        *y,
        content.w,
        MANO_SCRIPT_PROP_TEXT_AREA_HEIGHT,
    };

    const bool enabled =
        line != NULL && !mano_script_state_preview_active(state);

    if (mano_script_edit_chrome_text_area(
            frame,
            mano_widget_key("script-line-text",
                            sizeof("script-line-text") - 1U),
            area, state, enabled, alpha) &&
        line != NULL) {
        const char *text = mano_script_state_line_text(state)->data;

        mano_script_props_set_text(&line->text, text,
                                   text != NULL ? strlen(text) : 0);

        mano_script_editor_host_save_script(mano_game_script_ui(game));
    }

    *y += MANO_SCRIPT_PROP_TEXT_AREA_HEIGHT + MANO_SCRIPT_PROPS_MARGIN_BOTTOM;
}

void mano_script_props_column_draw_props(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t view,
                                         const mano_script_state_t *state,
                                         float alpha, mano_rect_t content,
                                         float *y) {
    const mano_script_editor_host_t *host = mano_game_script_ui(game);
    mano_script_line_t *line = mano_script_editor_host_selected_line(host);

    const mano_text_style_t label_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    mano_script_props_column_draw_music_row(game, frame, view, state, line,
                                            content, *y, &label_style, alpha);

    *y += MANO_ROW_HEIGHT + MANO_SCRIPT_PROP_ROW_GAP;

    mano_script_props_column_draw_scene_row(game, frame, view, state, content,
                                            *y, &label_style, alpha);

    *y += MANO_ROW_HEIGHT + MANO_SCRIPT_PROP_ROW_GAP;

    mano_script_props_column_draw_speaker_row(game, frame, view, state, line,
                                              content, *y, &label_style, alpha);

    *y += MANO_ROW_HEIGHT + MANO_SCRIPT_PROPS_MARGIN_BOTTOM;

    mano_script_props_column_draw_dialogue_text_row(game, frame, state, line,
                                                    alpha, content, y);
}
