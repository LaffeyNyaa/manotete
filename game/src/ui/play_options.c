#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_menus.h"
#include "manotete/game/ui/play_option_rows.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_PLAY_OPTION_HEIGHT 48.0F
#define MANO_PLAY_OPTION_PITCH 56.0F
#define MANO_PLAY_OPTION_MARGIN 8.0F
#define MANO_PLAY_OPTION_PADDING 28.0F
#define MANO_PLAY_OPTION_LABEL_PADDING 24.0F
#define MANO_PLAY_OPTIONS_MINIMUM_SHARE 0.32F
#define MANO_PLAY_OPTIONS_MAXIMUM_SHARE 0.60F
#define MANO_PLAY_OPTIONS_MAXIMUM_HEIGHT_SHARE 0.68F
#define MANO_PLAY_OPTION_FACE_ALPHA 0.5F

void mano_play_view_activate_option(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_play_menu_option_row_t *row) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver == NULL || !row->enabled) {
        return;
    }

    switch (row->kind) {
    case MANO_PLAY_MENU_OPTION_MOVE:
        mano_play_driver_submit_move(driver, (int)row->value);
        break;
    case MANO_PLAY_MENU_OPTION_STAND:
        mano_play_driver_submit_stand(driver, row->value);
        break;
    case MANO_PLAY_MENU_OPTION_EXPRESSION:
        mano_play_driver_submit_expression(driver, row->value);
        break;
    case MANO_PLAY_MENU_OPTION_TONE:
        if (row->value < (uint32_t)MANO_TTS_TONE_COUNT) {
            state->tone = (mano_tts_tone_t)row->value;
        }

        break;

    case MANO_PLAY_MENU_OPTION_PRESET: {
        const mano_play_room_driver_t *room =
            mano_play_driver_as_room_driver(driver);

        if (room != NULL) {
            mano_play_room_driver_submit_preset(room, row->value);
        }

        break;
    }
    case MANO_PLAY_MENU_OPTION_TELEPORT:
        mano_play_driver_submit_teleport(driver, row->value);
        break;
    case MANO_PLAY_MENU_OPTION_NONE:
        break;
    }

    mano_play_view_close_menus(view);
}

static mano_play_menu_option_kind_t
play_open_menu_kind(const mano_play_view_state_t *state) {
    if (state->menus.expression_open) {
        return MANO_PLAY_MENU_OPTION_EXPRESSION;
    }

    if (state->menus.tone_open) {
        return MANO_PLAY_MENU_OPTION_TONE;
    }

    if (state->menus.preset_open) {
        return MANO_PLAY_MENU_OPTION_PRESET;
    }

    if (state->menus.stand_open) {
        return MANO_PLAY_MENU_OPTION_STAND;
    }

    if (state->menus.teleport_open) {
        return MANO_PLAY_MENU_OPTION_TELEPORT;
    }

    return state->menus.move_open ? MANO_PLAY_MENU_OPTION_MOVE
                                  : MANO_PLAY_MENU_OPTION_NONE;
}

static void play_menu_rows_release(mano_play_menu_option_list_t *rows) {
    for (size_t index = 0U; index < rows->count; ++index) {
        free(rows->items[index].label);
    }

    rows->count = 0U;
}

static bool play_menu_rows_append(mano_play_menu_option_list_t *rows,
                                  const char *label, size_t size,
                                  mano_widget_id_t id,
                                  mano_play_menu_option_kind_t kind) {
    if (rows->count >= rows->capacity) {
        size_t next = rows->capacity != 0U ? rows->capacity : 8U;

        while (next <= rows->count) {
            next *= 2U;
        }

        mano_play_menu_option_row_t *items =
            realloc(rows->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        rows->items = items;
        rows->capacity = next;
    }

    char *copy = mano_ui_text_duplicate(label, size);

    if (copy == NULL) {
        return false;
    }

    rows->items[rows->count++] = (mano_play_menu_option_row_t){
        .label = copy,
        .id = id,
        .kind = kind,
        .enabled = true,
        .value = 0U,
        .text_width = 0.0F,
    };

    return true;
}

void mano_play_view_capture_rows(mano_play_view_t *view,
                                 const mano_game_t *game,
                                 const mano_frame_t *frame,
                                 mano_play_menu_option_kind_t kind) {
    (void)frame;
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);
    play_menu_rows_release(&state->menus.rows);

    if (room == NULL) {
        return;
    }

    switch (kind) {
    case MANO_PLAY_MENU_OPTION_MOVE:
        mano_play_option_rows_build_move(room, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_STAND:
        mano_play_option_rows_build_stand(room, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_EXPRESSION:
        mano_play_option_rows_build_expression(room, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_TONE:
        mano_play_option_rows_build_tone(view, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_PRESET:
        mano_play_option_rows_build_preset(room, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_TELEPORT:
        mano_play_option_rows_build_teleport(room, &state->menus.rows);
        break;
    case MANO_PLAY_MENU_OPTION_NONE:
        break;
    }

    const char *close_label = mano_play_tr("menuClose");

    (void)play_menu_rows_append(
        &state->menus.rows, close_label, strlen(close_label),
        mano_widget_key("play-option-close", sizeof("play-option-close") - 1U),
        MANO_PLAY_MENU_OPTION_NONE);

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const mano_text_style_t style =
        mano_play_measure_style((int)MANO_THEME_BODY_SIZE);

    float widest = 0.0F;

    for (size_t index = 0U; index < state->menus.rows.count; ++index) {
        const char *label = state->menus.rows.items[index].label;

        state->menus.rows.items[index].text_width = mano_text_engine_measure(
            (mano_text_engine_t *)engine, label, strlen(label), &style);

        widest = fmaxf(widest, state->menus.rows.items[index].text_width);
    }

    state->menus.rows_width = widest;
}

static void play_draw_option_rows(mano_play_view_t *view, mano_game_t *game,
                                  mano_frame_t *frame, mano_rect_t container,
                                  mano_play_option_row_layout_t layout) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-options-scroll", sizeof("play-options-scroll") - 1U);

    const float content_height =
        (float)state->menus.rows.count * MANO_PLAY_OPTION_PITCH;

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, container, content_height);

    float y = container.y + MANO_PLAY_OPTION_MARGIN - offset;

    for (size_t index = 0U; index < state->menus.rows.count; ++index) {
        const mano_play_menu_option_row_t *row =
            &state->menus.rows.items[index];

        const mano_rect_t box = {
            container.x,
            y,
            layout.row_width,
            MANO_PLAY_OPTION_HEIGHT,
        };

        if (mano_rect_bottom(box) >= container.y &&
            box.y <= mano_rect_bottom(container)) {
            const mano_button_style_t style = {
                .font_size = (int)MANO_THEME_BODY_SIZE,
                .disabled = !row->enabled,
                .alpha = layout.opacity,
                .face_alpha = MANO_PLAY_OPTION_FACE_ALPHA,
            };

            const char *shown = row->label;

            if (row->text_width > layout.label_width) {
                char *elided = NULL;

                if (mano_play_elided(frame, row->label, strlen(row->label),
                                     (int)MANO_THEME_BODY_SIZE,
                                     layout.label_width, &elided) == MANO_OK) {
                    (void)mano_play_text_set(&state->elided_label, elided,
                                             strlen(elided));

                    free(elided);
                    shown = mano_play_text_cstr(&state->elided_label);
                }
            }

            if (mano_button_widget_button(mano_frame_buttons(frame), row->id,
                                          box, shown, strlen(shown), &style)) {
                mano_play_view_activate_option(view, game, row);
            }
        }

        y += MANO_PLAY_OPTION_PITCH;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                container,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                layout.opacity);
}

void mano_play_view_draw_options(mano_play_view_t *view,
                                 const mano_game_t *game,
                                 const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_menu_option_kind_t kind = play_open_menu_kind(state);

    // A menu is built once and held until its fade ends so a scene change
    // cannot swap the options under the player.
    const bool fresh =
        kind != MANO_PLAY_MENU_OPTION_NONE &&
        (state->menus.fade.target == 0.0F || kind != state->menus.kind);

    if (kind != MANO_PLAY_MENU_OPTION_NONE) {
        state->menus.kind = kind;
    }

    if (fresh) {
        mano_play_view_capture_rows(view, game, frame, kind);

        mano_scroll_widget_reset(
            mano_frame_scrolling(frame),
            mano_widget_key("play-options-scroll",
                            sizeof("play-options-scroll") - 1U));
    }

    mano_play_fade_sync(&state->menus.fade, kind != MANO_PLAY_MENU_OPTION_NONE);

    (void)mano_play_fade_advance(
        &state->menus.fade,
        mano_frame_metrics_dt(mano_frame_metrics_of(frame)));

    const float opacity = mano_fade_alpha(&state->menus.fade);

    if (opacity <= 0.0F) {
        state->menus.kind = MANO_PLAY_MENU_OPTION_NONE;
        play_menu_rows_release(&state->menus.rows);
        return;
    }

    const mano_play_menu_option_kind_t shown_kind =
        kind != MANO_PLAY_MENU_OPTION_NONE ? kind : state->menus.kind;

    mano_input_block_t *guard = NULL;

    if (kind == MANO_PLAY_MENU_OPTION_NONE || opacity < 1.0F) {
        guard = mano_input_block_create(frame);
    }

    const mano_frame_metrics_t *metrics = mano_frame_metrics_of(frame);
    const float screen_width = (float)mano_frame_metrics_dp_width(metrics);
    const float screen_height = (float)mano_frame_metrics_dp_height(metrics);
    const float dim = opacity;
    (void)dim;

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(metrics),
        mano_color_scaled_alpha(mano_play_overlay_dim, opacity));

    if (shown_kind != MANO_PLAY_MENU_OPTION_NONE) {
        const float width =
            fminf(fmaxf(state->menus.rows_width + MANO_PLAY_OPTION_PADDING,
                        screen_width * MANO_PLAY_OPTIONS_MINIMUM_SHARE),
                  screen_width * MANO_PLAY_OPTIONS_MAXIMUM_SHARE);

        const float content_height =
            (float)state->menus.rows.count * MANO_PLAY_OPTION_PITCH;

        const float max_height =
            screen_height * MANO_PLAY_OPTIONS_MAXIMUM_HEIGHT_SHARE;

        const float height = fminf(content_height, max_height);

        const mano_rect_t container = {
            (screen_width - width) * 0.5F,
            (screen_height - height) * 0.5F,
            width,
            height,
        };

        const float row_width =
            mano_scroll_content_width(container, content_height);

        play_draw_option_rows(view, game, frame, container,
                              (mano_play_option_row_layout_t){
                                  .opacity = opacity,
                                  .row_width = row_width,
                                  .label_width = row_width -
                                                 (MANO_THEME_STROKE * 2.0F) -
                                                 MANO_PLAY_OPTION_LABEL_PADDING,
                              });
    }

    mano_input_block_destroy(guard);
}

void mano_play_view_draw_play_options(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame) {
    mano_play_view_draw_options(view, game, frame);
}
