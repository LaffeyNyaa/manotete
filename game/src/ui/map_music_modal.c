#include "manotete/game/ui/map_music_modal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_filesystem.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/store.h"
#include "manotete/game/play/music_arbitrator.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

const char mano_map_music_preview_owner = 0;

void mano_map_music_stop_preview(mano_game_t *game) {
    mano_map_editor_state_t *editor = mano_game_map_editor(game);

    if (!editor->has_music_preview_index) {
        return;
    }

    editor->has_music_preview_index = false;
    editor->music_preview_index = 0U;

    if (mano_game_audio(game) != NULL) {
        mano_play_music_arbitrator_release_music(
            mano_game_music_arbitrator(game), mano_game_audio(game),
            &mano_map_music_preview_owner);
    }
}

void mano_map_music_toggle_preview(mano_game_t *game, size_t index) {
    mano_map_t *map_data = mano_game_current_map(game);
    mano_map_editor_state_t *editor = mano_game_map_editor(game);

    if (map_data == NULL || index >= map_data->musics.count ||
        mano_game_audio(game) == NULL) {
        return;
    }

    if (editor->has_music_preview_index &&
        editor->music_preview_index == index) {
        mano_map_music_stop_preview(game);
        return;
    }

    const mano_music_track_t *track = &map_data->musics.items[index];

    const mano_text_result_t path = mano_store_path(
        mano_game_data(game), track->rel != NULL ? track->rel : "",
        track->rel != NULL ? strlen(track->rel) : 0U);

    if (path.status != MANO_OK || path.text == NULL) {
        return;
    }

    const mano_status_t status =
        mano_audio_play_music(mano_game_audio(game), path.text,
                              strlen(path.text), track->gain, true, 0.0F);

    free(path.text);

    if (status != MANO_OK) {
        mano_map_music_stop_preview(game);
        return;
    }

    mano_play_music_arbitrator_claim(mano_game_music_arbitrator(game),
                                     &mano_map_music_preview_owner);

    editor->has_music_preview_index = true;
    editor->music_preview_index = index;
}

void mano_map_music_delete_track(mano_game_t *game, size_t index) {
    mano_map_t *map_data = mano_game_current_map(game);

    if (map_data == NULL || index >= map_data->musics.count) {
        return;
    }

    char *relative =
        mano_ui_text_duplicate(map_data->musics.items[index].rel,
                               map_data->musics.items[index].rel != NULL
                                   ? strlen(map_data->musics.items[index].rel)
                                   : 0U);

    mano_map_editor_state_t *editor = mano_game_map_editor(game);

    if (editor->has_music_preview_index) {
        if (editor->music_preview_index == index) {
            mano_map_music_stop_preview(game);
        } else if (editor->music_preview_index > index) {
            --editor->music_preview_index;
        }
    }

    mano_map_music_remove(map_data, index);

    if (relative != NULL) {
        const mano_text_result_t path =
            mano_store_path(mano_game_data(game), relative, strlen(relative));

        if (path.status == MANO_OK && path.text != NULL) {
            (void)SDL_RemovePath(path.text);
            free(path.text);
        }

        free(relative);
    }

    (void)mano_store_map_save(mano_game_data(game), map_data);
}

void mano_map_music_toggle_global(mano_game_t *game, size_t index) {
    mano_map_t *map_data = mano_game_current_map(game);

    if (map_data == NULL || index >= map_data->musics.count) {
        return;
    }

    map_data->musics.items[index].global =
        !map_data->musics.items[index].global;

    (void)mano_store_map_save(mano_game_data(game), map_data);
}

void mano_map_music_sync_preview(mano_game_t *game) {
    if (mano_game_audio(game) != NULL &&
        mano_audio_music_failed(mano_game_audio(game)) &&
        mano_game_map_editor(game)->has_music_preview_index) {
        mano_map_music_stop_preview(game);
    }
}

bool mano_map_music_color_button(mano_frame_t *frame, mano_widget_id_t id,
                                 mano_rect_t box, const char *text,
                                 size_t text_size, bool engaged,
                                 float opacity) {
    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    const float alpha = fmaxf(0.0F, fminf(opacity, 1.0F));
    mano_widget_state_t *state = mano_frame_state(frame, id);
    const bool activated = mano_widget_pressable(frame, id, box, state, true);

    const float lift =
        mano_widget_approach_select(frame, state, engaged, MANO_ENABLE_SPEED);

    const mano_color_t face = mano_color_mix(
        mano_color_mix(
            mano_color_mix(mano_theme_control, mano_theme_primary, lift),
            mano_color_mix(mano_theme_control_hover, mano_theme_primary_hover,
                           lift),
            state->hover),
        mano_color_mix(mano_theme_control_press, mano_theme_primary_press,
                       lift),
        state->press);

    const mano_color_t line = mano_color_mix(
        mano_color_mix(
            mano_color_mix(mano_theme_border, mano_theme_border_strong, lift),
            mano_color_mix(mano_theme_border_hover, mano_theme_border_strong,
                           lift),
            state->hover),
        mano_color_mix(mano_theme_border_press, mano_theme_border_strong, lift),
        state->press);

    const mano_color_t tint =
        mano_color_mix(mano_theme_body_text, mano_theme_on_primary, lift);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, box, mano_color_scaled_alpha(face, alpha),
                                radius);

    mano_draw_list_stroke(draw, box, mano_color_scaled_alpha(line, alpha),
                          radius, MANO_THEME_STROKE);

    mano_screen_label(frame,
                      (mano_rect_t){.x = box.x + MANO_THEME_STROKE,
                                    .y = box.y,
                                    .w = box.w - (MANO_THEME_STROKE * 2.0F),
                                    .h = box.h},
                      text, text_size, MANO_THEME_BODY_SIZE,
                      mano_color_scaled_alpha(tint, alpha),
                      MANO_TEXT_ALIGN_CENTER);

    return activated;
}

mano_map_music_row_boxes_t mano_map_music_measure_row_boxes(mano_rect_t row) {
    const float delete_x = mano_rect_right(row) - MANO_MAP_MUSIC_DELETE_WIDTH;

    const float preview_x =
        delete_x - MANO_MAP_MUSIC_COLUMN_GAP - MANO_MAP_MUSIC_PREVIEW_WIDTH;

    const float global_x =
        preview_x - MANO_MAP_MUSIC_COLUMN_GAP - MANO_MAP_MUSIC_GLOBAL_WIDTH;

    return (mano_map_music_row_boxes_t){
        .global_x = global_x,
        .preview_x = preview_x,
        .delete_x = delete_x,
        .global_box = {.x = global_x,
                       .y = row.y + ((MANO_MAP_MUSIC_ROW_HEIGHT -
                                      MANO_MAP_MUSIC_GLOBAL_WIDTH) *
                                     0.5F),
                       .w = MANO_MAP_MUSIC_GLOBAL_WIDTH,
                       .h = MANO_MAP_MUSIC_GLOBAL_WIDTH},
        .preview_box = {.x = preview_x,
                        .y = row.y + ((MANO_MAP_MUSIC_ROW_HEIGHT -
                                       MANO_MAP_MUSIC_BUTTON_HEIGHT) *
                                      0.5F),
                        .w = MANO_MAP_MUSIC_PREVIEW_WIDTH,
                        .h = MANO_MAP_MUSIC_BUTTON_HEIGHT},
        .delete_box = {.x = delete_x,
                       .y = row.y + ((MANO_MAP_MUSIC_ROW_HEIGHT -
                                      MANO_MAP_MUSIC_BUTTON_HEIGHT) *
                                     0.5F),
                       .w = MANO_MAP_MUSIC_DELETE_WIDTH,
                       .h = MANO_MAP_MUSIC_BUTTON_HEIGHT},
    };
}

mano_map_music_modal_layout_t mano_map_music_measure_modal(size_t count) {
    const float rows_height = MANO_MAP_MUSIC_ROW_PITCH * (float)count;
    const float extra =
        count == 0U ? MANO_MAP_MUSIC_EMPTY_TOP + MANO_MAP_MUSIC_EMPTY_HEIGHT
                    : 0.0F;

    const float chrome = MANO_MAP_MUSIC_LIST_TOP + extra +
                         MANO_MAP_MUSIC_FOOTER_GAP +
                         MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float wanted =
        count == 0U ? 0.0F : fminf(MANO_MAP_MUSIC_LIST_MAX_HEIGHT, rows_height);

    return (mano_map_music_modal_layout_t){
        .rows_height = rows_height,
        .chrome = chrome,
        .shell_height = MANO_MAP_MUSIC_CONTENT_TITLE_HEIGHT + chrome + wanted,
    };
}

void mano_map_music_draw_row(mano_frame_t *frame, mano_game_t *game,
                             const mano_map_t *map_data, size_t index,
                             mano_rect_t row, float opacity) {
    if (index >= map_data->musics.count) {
        return;
    }

    const mano_music_track_t *track = &map_data->musics.items[index];
    const bool hover = mano_frame_hot(frame, row);

    const mano_widget_id_t row_id =
        mano_widget_key_index("music-row", 9, index);

    mano_widget_state_t *row_state = mano_frame_state(frame, row_id);

    const mano_anim_glide_t goal = {.target = hover ? 1.0F : 0.0F,
                                    .speed = MANO_MAP_MUSIC_HOVER_SPEED};

    (void)mano_frame_approach(frame, &row_state->hover, goal);

    if (row_state->hover > 0.0F) {
        const float alpha =
            row_state->hover * fmaxf(0.0F, fminf(opacity, 1.0F));

        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), row,
            mano_color_scaled_alpha(mano_theme_control_hover, alpha));
    }

    const mano_map_music_row_boxes_t boxes =
        mano_map_music_measure_row_boxes(row);

    mano_form_elided_label(
        frame,
        (mano_rect_t){.x = row.x,
                      .y = row.y,
                      .w = boxes.global_x - row.x,
                      .h = MANO_MAP_MUSIC_ROW_HEIGHT},
        track->name != NULL ? track->name : "",
        track->name != NULL ? strlen(track->name) : 0U, MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT);

    const bool global_now = mano_button_widget_checkbox(
        mano_frame_buttons(frame),
        mano_widget_key_index("music-global", sizeof("music-global") - 1U,
                              index),
        boxes.global_box, track->global, true, opacity);

    if (global_now != track->global) {
        mano_map_music_toggle_global(game, index);
    }

    const bool previewing =
        mano_game_map_editor(game)->has_music_preview_index &&
        mano_game_map_editor(game)->music_preview_index == index;

    const char *preview_label =
        previewing ? TR("musicStopPreview") : TR("musicPreview");

    if (mano_map_music_color_button(
            frame, mano_widget_key_index("music-preview", 13, index),
            boxes.preview_box, preview_label, strlen(preview_label), previewing,
            opacity)) {
        mano_map_music_toggle_preview(game, index);
    }

    if (mano_map_music_color_button(
            frame, mano_widget_key_index("music-delete", 12, index),
            boxes.delete_box, "×", 2U, false, opacity)) {
        mano_map_music_delete_track(game, index);
    }
}

void mano_map_music_draw_header_and_rows(
    mano_frame_t *frame, mano_game_t *game, const mano_map_t *map_data,
    mano_rect_t content, const mano_map_music_modal_layout_t *layout,
    float opacity) {
    const float head_y = content.y + MANO_MAP_MUSIC_HEAD_TOP;

    const float delete_x =
        content.x + layout->rows_width - MANO_MAP_MUSIC_DELETE_WIDTH;

    const float preview_x =
        delete_x - MANO_MAP_MUSIC_COLUMN_GAP - MANO_MAP_MUSIC_PREVIEW_WIDTH;

    const float global_x =
        preview_x - MANO_MAP_MUSIC_COLUMN_GAP - MANO_MAP_MUSIC_GLOBAL_WIDTH;

    const mano_color_t tint =
        mano_color_scaled_alpha(mano_theme_secondary, opacity);

    const char *name = TR("musicName");
    const char *global = TR("musicGlobalPlay");

    const float name_width = global_x - content.x;

    if (name_width > 0.0F) {
        mano_screen_label_elided(frame,
                                 (mano_rect_t){.x = content.x,
                                               .y = head_y,
                                               .w = name_width,
                                               .h = MANO_MAP_MUSIC_HEAD_HEIGHT},
                                 name, strlen(name), MANO_MAP_MUSIC_HEAD_SIZE,
                                 tint, MANO_TEXT_ALIGN_LEFT);
    }

    // "Global play" centers on the checkbox column and yields width before it
    // could touch the Add button sharing this row.
    const float global_center = global_x + (MANO_MAP_MUSIC_GLOBAL_WIDTH * 0.5F);

    const float right_room =
        layout->add_box.x - MANO_MAP_MUSIC_COLUMN_GAP - global_center;

    const float left_room = global_center - content.x;

    const float half_room = fminf(right_room, left_room);

    if (half_room > 0.0F) {
        const mano_text_style_t head_style = mano_make_text_style(
            MANO_MAP_MUSIC_HEAD_SIZE, tint, MANO_TEXT_ALIGN_CENTER,
            MANO_MAP_MUSIC_HEAD_HEIGHT, MANO_FONT_FACE_BODY);

        const float natural = mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)), global,
            strlen(global), &head_style);

        const float max_width = half_room * 2.0F;
        const float padded = natural + 2.0F;
        const float width = padded < max_width ? padded : max_width;

        const mano_rect_t global_box = {
            .x = global_center - (width * 0.5F),
            .y = head_y,
            .w = width,
            .h = MANO_MAP_MUSIC_HEAD_HEIGHT,
        };

        if (padded <= max_width) {
            (void)mano_screen_label(frame, global_box, global, strlen(global),
                                    MANO_MAP_MUSIC_HEAD_SIZE, tint,
                                    MANO_TEXT_ALIGN_CENTER);
        } else {
            mano_screen_label_elided(frame, global_box, global, strlen(global),
                                     MANO_MAP_MUSIC_HEAD_SIZE, tint,
                                     MANO_TEXT_ALIGN_CENTER);
        }
    }

    const mano_widget_id_t scroll_id = mano_widget_key("music-scroll", 12);

    const float offset =
        mano_scroll_widget_area(mano_frame_scrolling(frame), scroll_id,
                                layout->list_box, layout->rows_height);

    for (size_t index = 0U; index < map_data->musics.count; ++index) {
        const mano_rect_t row = {
            .x = content.x,
            .y = layout->list_box.y + MANO_MAP_MUSIC_ROW_INSET +
                 (MANO_MAP_MUSIC_ROW_PITCH * (float)index) - offset,
            .w = layout->rows_width,
            .h = MANO_MAP_MUSIC_ROW_HEIGHT,
        };

        mano_map_music_draw_row(frame, game, map_data, index, row, opacity);
    }

    const mano_scroll_view_t view = {.content_height = layout->rows_height,
                                     .offset = offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                layout->list_box, view, opacity);

    if (map_data->musics.count == 0U) {
        const char *empty = TR("musicEmpty");

        mano_screen_label(frame,
                          (mano_rect_t){.x = content.x,
                                        .y = content.y +
                                             MANO_MAP_MUSIC_LIST_TOP +
                                             MANO_MAP_MUSIC_EMPTY_TOP,
                                        .w = content.w,
                                        .h = MANO_MAP_MUSIC_EMPTY_HEIGHT},
                          empty, strlen(empty), MANO_THEME_BODY_SIZE, tint,
                          MANO_TEXT_ALIGN_LEFT);
    }
}
