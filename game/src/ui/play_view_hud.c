#include <math.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_timeline_caption.h"
#include "manotete/game/ui/play_timeline_meter.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/text_shadow.h"

#define MANO_PLAY_HUD_SIDE 24.0F
#define MANO_PLAY_HUD_TOP 18.0F
#define MANO_PLAY_HUD_HEIGHT 34.0F
#define MANO_PLAY_HUD_GAP 8.0F
#define MANO_PLAY_HUD_ACTION_GAP 6.0F
#define MANO_PLAY_HUD_ACTION_FLOOR 116.0F
#define MANO_PLAY_HUD_TOP_MINIMUM 124.0F
#define MANO_PLAY_HUD_TIME_SHADOW_ALPHA 0.55F
#define MANO_PLAY_HUD_ITEM_SEARCH_COOLDOWN_SECONDS 5.0F
#define MANO_PLAY_HUD_FACE_ALPHA 0.5F
#define MANO_PLAY_HUD_TIMELINE_ROW_HEIGHT 30.0F
#define MANO_PLAY_HUD_TIME_WIDTH 150.0F

typedef struct mano_play_timeline_bounds {
    float actions_top;
    float pause_width;
} mano_play_timeline_bounds_t;

typedef enum mano_play_hud_action_kind {
    MANO_PLAY_HUD_ACTION_SERVER = 0,
    MANO_PLAY_HUD_ACTION_CHARACTERS,
    MANO_PLAY_HUD_ACTION_HISTORY,
    MANO_PLAY_HUD_ACTION_SEARCH,
    MANO_PLAY_HUD_ACTION_BACKPACK,
    MANO_PLAY_HUD_ACTION_STAND,
    MANO_PLAY_HUD_ACTION_TELEPORT,
    MANO_PLAY_HUD_ACTION_MOVE,
} mano_play_hud_action_kind_t;

typedef struct mano_play_hud_action {
    mano_play_hud_action_kind_t kind;
    const char *id;
    const char *key;
    bool visible;
} mano_play_hud_action_t;

static const char *const play_hud_action_keys[7] = {
    "playButtonServer", "playButtonCharacters", "playButtonHistory",
    "playButtonSearch", "playButtonBackpack",   "playButtonStanding",
    "playButtonMove",
};

static const char *const play_hud_action_ids[7] = {
    "play-server",   "play-characters", "play-history", "play-search",
    "play-backpack", "play-stand",      "play-move",
};

static const mano_play_hud_action_kind_t play_hud_action_kinds[7] = {
    MANO_PLAY_HUD_ACTION_SERVER,   MANO_PLAY_HUD_ACTION_CHARACTERS,
    MANO_PLAY_HUD_ACTION_HISTORY,  MANO_PLAY_HUD_ACTION_SEARCH,
    MANO_PLAY_HUD_ACTION_BACKPACK, MANO_PLAY_HUD_ACTION_STAND,
    MANO_PLAY_HUD_ACTION_MOVE,
};

static mano_button_style_t play_hud_button_style(void) {
    return (mano_button_style_t){
        .font_size = MANO_THEME_SMALL_SIZE,
        .face_alpha = MANO_PLAY_HUD_FACE_ALPHA,
    };
}

static void play_hud_action_specs(bool observer, bool items_shown,
                                  mano_play_hud_action_t out[7]) {
    for (size_t index = 0U; index < 7U; ++index) {
        out[index] = (mano_play_hud_action_t){
            .kind = play_hud_action_kinds[index],
            .id = play_hud_action_ids[index],
            .key = play_hud_action_keys[index],
            .visible = index < 3U || index > 4U ||
                       (items_shown && (index == 3U || index == 4U)),
        };
    }

    if (observer) {
        out[5].kind = MANO_PLAY_HUD_ACTION_TELEPORT;
        out[5].id = "play-teleport";
        out[5].key = "playButtonTeleport";
    }
}

void mano_play_view_measure_hud(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    if (state->stage.hud_measured) {
        return;
    }

    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const bool replay =
        recordings != NULL && mano_recording_flow_playback(recordings) != NULL;

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    const bool observer =
        driver != NULL && mano_play_driver_observer_mode(driver);

    const bool items_shown = !replay && !observer;

    const char *back_key = replay ? "commonBack" : "commonBackToMenu";
    const char *back = mano_play_tr(back_key);

    const float back_width =
        mano_screen_button_width(frame, back, strlen(back),
                                 (mano_button_metrics_t){
                                     .size = MANO_THEME_SMALL_SIZE,
                                     .padding = 12.0F,
                                     .height = MANO_PLAY_HUD_HEIGHT,
                                 });

    state->stage.hud.back = fmaxf(MANO_PLAY_HUD_TOP_MINIMUM, back_width);
    const char *admin = mano_play_tr("adminPanel");

    state->stage.hud.admin =
        fmaxf(MANO_PLAY_HUD_TOP_MINIMUM,
              mano_screen_button_width(frame, admin, strlen(admin),
                                       (mano_button_metrics_t){
                                           .size = MANO_THEME_SMALL_SIZE,
                                           .padding = 12.0F,
                                           .height = MANO_PLAY_HUD_HEIGHT,
                                       }));

    const char *keys[7] = {
        "playButtonServer",
        "playButtonCharacters",
        "playButtonHistory",
        "playButtonSearch",
        "playButtonBackpack",
        observer ? "playButtonTeleport" : "playButtonStanding",
        "playButtonMove",
    };

    float widest = 0.0F;

    for (size_t index = 0U; index < 7U; ++index) {
        if (index == 3U || index == 4U) {
            if (!items_shown) {
                continue;
            }
        }

        const char *label = mano_play_tr(keys[index]);

        widest = fmaxf(
            widest, mano_screen_button_width(frame, label, strlen(label),
                                             (mano_button_metrics_t){
                                                 .size = MANO_THEME_SMALL_SIZE,
                                                 .padding = 12.0F,
                                                 .height = MANO_PLAY_HUD_HEIGHT,
                                             }));
    }

    const float action_width = fmaxf(MANO_PLAY_HUD_ACTION_FLOOR, widest);

    for (size_t index = 0U; index < 7U; ++index) {
        state->stage.hud.actions[index] = action_width;
    }

    const char *pause = mano_play_tr("playButtonPause");
    const char *resume = mano_play_tr("playButtonResume");

    state->stage.hud.pause[0] =
        fmaxf(MANO_PLAY_HUD_HEIGHT * 2.0F,
              mano_screen_button_width(frame, pause, strlen(pause),
                                       (mano_button_metrics_t){
                                           .size = MANO_THEME_SMALL_SIZE,
                                           .padding = 12.0F,
                                           .height = MANO_PLAY_HUD_HEIGHT,
                                       }));

    state->stage.hud.pause[1] =
        fmaxf(MANO_PLAY_HUD_HEIGHT * 2.0F,
              mano_screen_button_width(frame, resume, strlen(resume),
                                       (mano_button_metrics_t){
                                           .size = MANO_THEME_SMALL_SIZE,
                                           .padding = 12.0F,
                                           .height = MANO_PLAY_HUD_HEIGHT,
                                       }));

    state->stage.hud_measured = true;
}

static mano_play_hud_action_rows_t
play_stack_hud_actions(const mano_play_view_state_t *state, const bool shown[7],
                       float available) {
    mano_play_hud_action_rows_t rows = {{0}, 0};
    float run = 0.0F;
    int current = 0;
    bool started = false;

    for (size_t index = 0U; index < 7U; ++index) {
        rows.row[index] = current;

        if (!shown[index]) {
            continue;
        }

        const float width = state->stage.hud.actions[index];

        if (!started) {
            run = width;
            started = true;
            continue;
        }

        if (run + MANO_PLAY_HUD_ACTION_GAP + width > available) {
            current += 1;
            run = width;
            rows.row[index] = current;
        } else {
            run += MANO_PLAY_HUD_ACTION_GAP + width;
        }
    }

    rows.count = current + 1;
    return rows;
}

static void play_hud_action_lefts(const mano_play_view_state_t *state,
                                  const bool shown[7],
                                  const mano_play_hud_action_rows_t *rows,
                                  float right, float out[7]) {
    for (int row = 0; row < rows->count; ++row) {
        float run = 0.0F;
        int items = 0;

        for (size_t index = 0U; index < 7U; ++index) {
            if (!shown[index] || rows->row[index] != row) {
                continue;
            }

            run += state->stage.hud.actions[index];
            items += 1;
        }

        if (items == 0) {
            continue;
        }

        float x = right - run - (MANO_PLAY_HUD_ACTION_GAP * (float)(items - 1));

        for (size_t index = 0U; index < 7U; ++index) {
            if (!shown[index] || rows->row[index] != row) {
                continue;
            }

            out[index] = x;
            x += state->stage.hud.actions[index] + MANO_PLAY_HUD_ACTION_GAP;
        }
    }
}

static mano_play_replay_timeline_layout_t
play_layout_timeline(mano_rect_t dialog_box,
                     const mano_play_timeline_bounds_t *bounds, double duration,
                     float fraction) {
    const float timeline_top = bounds->actions_top - MANO_PLAY_HUD_GAP -
                               MANO_PLAY_HUD_TIMELINE_ROW_HEIGHT;

    const mano_rect_t row = {
        dialog_box.x,
        timeline_top,
        dialog_box.w,
        MANO_PLAY_HUD_TIMELINE_ROW_HEIGHT,
    };

    const mano_rect_t bar = {
        row.x + bounds->pause_width + MANO_PLAY_HUD_GAP,
        row.y + (row.h * 0.5F) - 4.0F,
        fmaxf(1.0F, row.w - bounds->pause_width - MANO_PLAY_HUD_TIME_WIDTH -
                        (MANO_PLAY_HUD_GAP * 2.0F)),
        8.0F,
    };

    return (mano_play_replay_timeline_layout_t){
        .row = row,
        .bar = bar,
        .pause_width = bounds->pause_width,
        .fraction = fraction,
        .duration = duration,
    };
}

static void
play_draw_replay_pause(mano_game_t *game, mano_frame_t *frame,
                       const mano_play_replay_timeline_layout_t *layout) {
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const bool paused =
        recordings != NULL && mano_recording_flow_play_paused(recordings);

    const char *label =
        mano_play_tr(paused ? "playButtonResume" : "playButtonPause");

    const mano_button_style_t style = play_hud_button_style();

    const mano_rect_t box = {
        layout->row.x,
        layout->row.y,
        layout->pause_width,
        layout->row.h,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-pause", sizeof("play-pause") - 1U), box,
            label, strlen(label), &style)) {
        mano_game_request_replay_pause_toggle(game);
    }
}

static void
play_draw_replay_meter(mano_play_view_t *view, mano_game_t *game,
                       mano_frame_t *frame,
                       const mano_play_replay_timeline_layout_t *layout) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_rect_t row = layout->row;
    const mano_rect_t bar = layout->bar;
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const bool paused =
        recordings != NULL && mano_recording_flow_play_paused(recordings);

    const mano_color_t meter =
        mano_play_timeline_meter_color(frame, state->timeline_dragging);

    mano_draw_list_fill_rounded(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), bar,
        mano_theme_control, mano_uniform_corners(4.0F));

    mano_play_timeline_meter_fill(frame, bar, layout->fraction, meter);

    // The painted bar is only 8dp tall, which a fingertip never lands on, so
    // the area that starts a seek is the row's own height while the bar keeps
    // its authored look.
    const float seek_height = fmaxf(32.0F, row.h);

    const mano_rect_t seek_area = {
        bar.x,
        bar.y + (bar.h * 0.5F) - (seek_height * 0.5F),
        bar.w,
        seek_height,
    };

    const mano_widget_id_t timeline_id =
        mano_widget_key("play-timeline", sizeof("play-timeline") - 1U);

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);

    if (mano_frame_hot(frame, seek_area) && buttons.pressed &&
        mano_focus_state_pressed_id(focus) == 0) {
        mano_focus_state_set_pressed_id(focus, timeline_id);
        state->timeline_dragging = true;
        state->timeline_was_paused = paused;

        if (!paused) {
            mano_game_request_replay_pause_toggle(game);
        }
    }

    if (!state->timeline_dragging) {
        return;
    }

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const float pointer_fraction =
        fminf(fmaxf((mouse.x - bar.x) / fmaxf(1.0F, bar.w), 0.0F), 1.0F);

    mano_play_timeline_meter_fill(frame, bar, pointer_fraction, meter);

    mano_game_request_replay_seek(game,
                                  (double)pointer_fraction * layout->duration);

    // The finger belongs to the seek until it lifts, so the dialogue the
    // timeline sits above refuses its own one-finger drag for the gesture.
    mano_focus_state_set_touch_capture(focus, timeline_id);

    if (!mano_widget_pointer_held(frame)) {
        state->timeline_dragging = false;

        const bool now_paused =
            recordings != NULL && mano_recording_flow_play_paused(recordings);

        if (!state->timeline_was_paused && now_paused) {
            mano_game_request_replay_pause_toggle(game);
        }
    }
}

static void
play_draw_replay_clock(mano_play_view_t *view, mano_game_t *game,
                       mano_frame_t *frame,
                       const mano_play_replay_timeline_layout_t *layout) {
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const double position = recordings != NULL
                                ? mano_recording_flow_play_position(recordings)
                                : 0.0;

    const char *time_text = mano_play_timeline_caption_text(
        &mano_play_view_state(view)->timeline_caption,
        (mano_play_timeline_marks_t){
            .position = position,
            .duration = layout->duration,
        });

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE, mano_theme_secondary, MANO_TEXT_ALIGN_RIGHT,
        layout->row.h, MANO_FONT_FACE_BODY);

    const mano_rect_t time_box = {
        mano_rect_right(layout->row) - MANO_PLAY_HUD_TIME_WIDTH,
        layout->row.y,
        MANO_PLAY_HUD_TIME_WIDTH,
        layout->row.h,
    };

    mano_draw_text_shadow(frame, time_text, strlen(time_text), time_box, &style,
                          MANO_PLAY_HUD_TIME_SHADOW_ALPHA);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          time_text, strlen(time_text), time_box, &style);
}

void mano_play_view_draw_replay_timeline(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t dialog_box,
                                         float actions_top) {
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const double duration = recordings != NULL
                                ? mano_recording_flow_play_duration(recordings)
                                : 0.0;

    const double position = recordings != NULL
                                ? mano_recording_flow_play_position(recordings)
                                : 0.0;

    const bool paused =
        recordings != NULL && mano_recording_flow_play_paused(recordings);

    const double shown = fminf(
        fmaxf(mano_play_view_state(view)->timeline_dragging ? 0.0 : position,
              0.0),
        duration > 0.0 ? duration : 0.0);

    const float fraction = duration > 0.0 ? (float)(shown / duration) : 0.0F;

    const mano_play_replay_timeline_layout_t layout = play_layout_timeline(
        dialog_box,
        &(mano_play_timeline_bounds_t){
            .actions_top = actions_top,
            .pause_width =
                mano_play_view_state(view)->stage.hud.pause[paused ? 1 : 0],
        },
        duration, fraction);

    play_draw_replay_pause(game, frame, &layout);
    play_draw_replay_meter(view, game, frame, &layout);
    play_draw_replay_clock(view, game, frame, &layout);
}

static void play_draw_hud_top_buttons(mano_play_view_t *view, mano_game_t *game,
                                      mano_frame_t *frame, bool replay) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *back = mano_play_tr(replay ? "commonBack" : "commonBackToMenu");
    const mano_button_style_t style = play_hud_button_style();

    const mano_rect_t back_box = {
        MANO_PLAY_HUD_SIDE,
        MANO_PLAY_HUD_TOP,
        state->stage.hud.back,
        MANO_PLAY_HUD_HEIGHT,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-back", sizeof("play-back") - 1U), back_box,
            back, strlen(back), &style)) {
        mano_play_view_close_menus(view);
        *mano_game_return_menu_confirm_open(game) = true;
    }

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver != NULL && mano_play_driver_admin_available(driver)) {
        const mano_rect_t admin_box = {
            mano_rect_right(back_box) + MANO_PLAY_HUD_GAP,
            MANO_PLAY_HUD_TOP,
            state->stage.hud.admin,
            MANO_PLAY_HUD_HEIGHT,
        };

        const char *admin = mano_play_tr("adminPanel");

        if (mano_button_widget_button(
                mano_frame_buttons(frame),
                mano_widget_key("play-admin", sizeof("play-admin") - 1U),
                admin_box, admin, strlen(admin), &style)) {
            mano_play_view_close_menus(view);
            state->admin_open = true;
        }
    }
}

static void play_draw_hud_action_buttons(
    mano_play_view_t *view, mano_game_t *game, mano_frame_t *frame,
    const mano_play_hud_action_rows_t *rows, const float lefts[7],
    float first_row_y, bool observer, bool show_items) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_hud_action_t actions[7];
    play_hud_action_specs(observer, show_items, actions);
    const float pitch_y = MANO_PLAY_HUD_HEIGHT + MANO_PLAY_HUD_ACTION_GAP;

    for (size_t index = 0U; index < 7U; ++index) {
        if (!actions[index].visible) {
            continue;
        }

        const mano_rect_t box = {
            lefts[index],
            first_row_y + ((float)rows->row[index] * pitch_y),
            state->stage.hud.actions[index],
            MANO_PLAY_HUD_HEIGHT,
        };

        mano_button_style_t style = play_hud_button_style();

        if (actions[index].kind == MANO_PLAY_HUD_ACTION_SEARCH) {
            style.disabled = state->item_search_cooldown > 0.0F;
        }

        const mano_widget_id_t id =
            mano_widget_key(actions[index].id, strlen(actions[index].id));

        const char *label = mano_play_tr(actions[index].key);

        if (mano_button_widget_button(mano_frame_buttons(frame), id, box, label,
                                      strlen(label), &style)) {
            mano_play_view_close_menus(view);

            switch (actions[index].kind) {
            case MANO_PLAY_HUD_ACTION_SERVER:
                state->server_open = true;
                break;
            case MANO_PLAY_HUD_ACTION_CHARACTERS:
                state->characters_open = true;
                break;
            case MANO_PLAY_HUD_ACTION_HISTORY:
                state->history_view.open = true;
                break;

            case MANO_PLAY_HUD_ACTION_SEARCH: {
                const mano_play_driver_t *active =
                    mano_game_active_play_driver_const(game);

                const mano_play_room_driver_t *driver =
                    mano_play_driver_as_room_driver(active);

                if (driver != NULL) {
                    mano_play_room_driver_submit_item_action(
                        driver, MANO_ITEM_ACTION_SEARCH, 0U, 0U);

                    state->item_search_cooldown =
                        MANO_PLAY_HUD_ITEM_SEARCH_COOLDOWN_SECONDS;
                }

                break;
            }
            case MANO_PLAY_HUD_ACTION_BACKPACK:
                state->backpack.open = true;
                break;
            case MANO_PLAY_HUD_ACTION_STAND:
                state->menus.stand_open = true;
                break;
            case MANO_PLAY_HUD_ACTION_TELEPORT:
                state->menus.teleport_open = true;
                break;
            case MANO_PLAY_HUD_ACTION_MOVE:
                state->menus.move_open = true;
                break;
            }
        }
    }
}

void mano_play_view_draw_hud(mano_play_view_t *view, const mano_game_t *game,
                             const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    const bool replay =
        recordings != NULL && mano_recording_flow_playback(recordings) != NULL;

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    const bool observer =
        driver != NULL && mano_play_driver_observer_mode(driver);

    const bool show_items = !replay && !observer;

    const bool shown[7] = {true,       true, true, show_items,
                           show_items, true, true};

    mano_play_view_measure_hud(view, game, frame);
    play_draw_hud_top_buttons(view, game, frame, replay);

    const mano_rect_t dialog_box = mano_play_dialogue_box(frame);

    // The row hangs from the dialog's right edge and can only grow left to the
    // screen's own margin, so a button that would pass it takes a row above
    // instead of an unreachable place off screen.
    const mano_play_hud_action_rows_t rows = play_stack_hud_actions(
        state, shown, mano_rect_right(dialog_box) - MANO_PLAY_HUD_SIDE);

    float lefts[7] = {0};

    play_hud_action_lefts(state, shown, &rows, mano_rect_right(dialog_box),
                          lefts);

    const float pitch_y = MANO_PLAY_HUD_HEIGHT + MANO_PLAY_HUD_ACTION_GAP;

    const float rows_top = dialog_box.y - MANO_PLAY_DIALOGUE_TOP_GAP -
                           MANO_PLAY_HUD_HEIGHT -
                           ((float)(rows.count - 1) * pitch_y);

    // The stack grows upward from the row nearest the dialog and stops short
    // of the Back button rather than climbing over it.
    const float first_row_y = fmaxf(
        MANO_PLAY_HUD_TOP + MANO_PLAY_HUD_HEIGHT + MANO_PLAY_HUD_GAP, rows_top);

    state->stage.hud.actions_top = first_row_y;

    play_draw_hud_action_buttons(view, game, frame, &rows, lefts, first_row_y,
                                 observer, show_items);

    if (replay) {
        mano_play_view_draw_replay_timeline(view, game, frame, dialog_box,
                                            first_row_y);
    }
}
