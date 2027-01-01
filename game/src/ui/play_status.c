#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_MODERATION_HOLD_MS 3200U
#define MANO_PLAY_MODERATION_TOP_SHARE 0.38F
#define MANO_PLAY_MODERATION_HEIGHT 72.0F
#define MANO_PLAY_MODERATION_SIZE 56
#define MANO_PLAY_VOICE_LABEL_SIZE 15

static const char *play_voice_status_label(mano_voice_status_phase_t phase) {
    switch (phase) {
    case MANO_VOICE_STATUS_TRANSLATING:
        return mano_play_tr("playVoiceTranslating");
    case MANO_VOICE_STATUS_SYNTHESIZING:
        return mano_play_tr("playVoiceSynthesizing");
    case MANO_VOICE_STATUS_CLEAR:
    default:
        return "";
    }
}

static bool play_text_equal(const mano_text_buffer_t *text, const char *value) {
    const char *current = mano_play_text_cstr(text);
    return strcmp(current, value) == 0;
}

void mano_play_view_draw_voice_status(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const bool has_listener_scene = room->has_listener_scene;
    const int32_t listener_scene = room->listener_scene;

    const mano_voice_status_phase_t phase =
        room->voice_status.has_scene == has_listener_scene &&
                (!has_listener_scene ||
                 room->voice_status.scene == listener_scene)
            ? room->voice_status.phase
            : MANO_VOICE_STATUS_CLEAR;

    const char *desired = play_voice_status_label(phase);
    const float dt = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    if (state->script_panel.voice_status_swapping) {
        if (play_text_equal(&state->script_panel.voice_status_text, desired)) {
            state->script_panel.voice_status_swapping = false;
        } else {
            (void)mano_play_text_set(&state->script_panel.voice_status_next,
                                     desired, strlen(desired));

            mano_play_fade_sync(&state->script_panel.voice_status, false);
            (void)mano_play_fade_advance(&state->script_panel.voice_status, dt);

            if (!mano_play_fade_visible(&state->script_panel.voice_status)) {
                (void)mano_play_text_set(
                    &state->script_panel.voice_status_text,
                    mano_play_text_cstr(&state->script_panel.voice_status_next),
                    strlen(mano_play_text_cstr(
                        &state->script_panel.voice_status_next)));

                state->script_panel.voice_status_swapping = false;

                mano_play_fade_sync(
                    &state->script_panel.voice_status,
                    state->script_panel.voice_status_text.size != 0U);

                (void)mano_play_fade_advance(&state->script_panel.voice_status,
                                             dt);
            }

            return;
        }
    } else if (!play_text_equal(&state->script_panel.voice_status_text,
                                desired)) {
        if (mano_play_fade_visible(&state->script_panel.voice_status)) {
            state->script_panel.voice_status_swapping = true;

            (void)mano_play_text_set(&state->script_panel.voice_status_next,
                                     desired, strlen(desired));

            mano_play_fade_sync(&state->script_panel.voice_status, false);
            (void)mano_play_fade_advance(&state->script_panel.voice_status, dt);
            return;
        }

        (void)mano_play_text_set(&state->script_panel.voice_status_text,
                                 desired, strlen(desired));
    }

    mano_play_fade_sync(&state->script_panel.voice_status,
                        state->script_panel.voice_status_text.size != 0U);

    (void)mano_play_fade_advance(&state->script_panel.voice_status, dt);
}

void mano_play_view_draw_play_status(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_view_draw_voice_status(view, game, frame);

    if (state->script_panel.voice_status_text.size != 0U &&
        mano_play_fade_visible(&state->script_panel.voice_status)) {
        mano_text_style_t style =
            mano_play_measure_style(MANO_PLAY_VOICE_LABEL_SIZE);

        const float height = mano_text_engine_line_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

        const mano_rect_t dialog_box = mano_play_dialogue_box(frame);

        const mano_rect_t box = {
            dialog_box.x, dialog_box.y - MANO_PLAY_DIALOGUE_TOP_GAP - height,
            dialog_box.w, height};

        const char *text =
            mano_play_text_cstr(&state->script_panel.voice_status_text);

        (void)mano_play_label(
            frame, box, text, strlen(text), MANO_PLAY_VOICE_LABEL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary,
                                    state->script_panel.voice_status.current),
            MANO_TEXT_ALIGN_LEFT);
    }

    mano_play_view_draw_moderation_notice(view, game, frame);
}

void mano_play_view_draw_moderation_notice(mano_play_view_t *view,
                                           const mano_game_t *game,
                                           const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const bool active =
        room->moderation_notice != NULL && room->moderation_notice[0] != '\0' &&
        (uint64_t)SDL_GetTicks() - room->moderation_notice_ticks <
            MANO_PLAY_MODERATION_HOLD_MS;

    if (active && !play_text_equal(&state->moderation_notice_text,
                                   room->moderation_notice)) {
        (void)mano_play_text_set(&state->moderation_notice_text,
                                 room->moderation_notice,
                                 strlen(room->moderation_notice));
    }

    const float dt = mano_frame_metrics_dt(mano_frame_metrics_of(frame));
    mano_play_fade_sync(&state->moderation_notice, active);
    (void)mano_play_fade_advance(&state->moderation_notice, dt);

    if (!mano_play_fade_visible(&state->moderation_notice) ||
        state->moderation_notice_text.size == 0U) {
        return;
    }

    const mano_frame_metrics_t *metrics = mano_frame_metrics_of(frame);

    const mano_rect_t box = {
        0.0F,
        (float)mano_frame_metrics_dp_height(metrics) *
            MANO_PLAY_MODERATION_TOP_SHARE,
        (float)mano_frame_metrics_dp_width(metrics),
        MANO_PLAY_MODERATION_HEIGHT,
    };

    mano_text_style_t style =
        mano_play_measure_style(MANO_PLAY_MODERATION_SIZE);

    style.face = MANO_FONT_FACE_TITLE;
    style.align = MANO_TEXT_ALIGN_CENTER;
    style.line_height = MANO_PLAY_MODERATION_HEIGHT;
    style.wrap = true;

    style.tint = mano_color_scaled_alpha(mano_theme_error,
                                         state->moderation_notice.current);

    const char *text = mano_play_text_cstr(&state->moderation_notice_text);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          text, strlen(text), box, &style);
}
