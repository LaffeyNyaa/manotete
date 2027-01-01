#include "manotete/game/ui/play_navigation.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state_types.h"

#define MANO_PLAY_RETURN_CONFIRMATION_SPEED 5.0F

static bool play_consume_enter(mano_frame_t *frame) {
    return mano_frame_consume_key(frame, SDLK_RETURN) ||
           mano_frame_consume_key(frame, SDLK_KP_ENTER);
}

static void play_leave(mano_game_t *game) {
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver != NULL) {
        mano_play_driver_stop_history_voice(driver);
    }

    if (mano_recording_flow_playback(mano_game_recordings(game)) != NULL) {
        mano_game_stop_recording_playback(game);
        mano_game_set_screen(game, MANO_SCREEN_RECORDING_MANAGER);
        return;
    }

    mano_game_set_screen(game, MANO_SCREEN_MENU);
}

void mano_play_navigation_clear_text_focus(const mano_frame_t *frame) {
    mano_focus_state_set_focus_id(mano_frame_focus(frame), 0);
    mano_focus_state_clear_text_focus(mano_frame_focus(frame));
}

bool mano_play_navigation_overlay_visible(const mano_game_t *game) {
    if (game == NULL) {
        return false;
    }

    if (mano_overlay_blocking(game) ||
        mano_package_flow_active_modal(mano_game_packages(
            (mano_game_t *)game)) != MANO_PACKAGE_MODAL_NONE) {
        return true;
    }

    const mano_overlay_state_t *overlays = mano_game_overlays(game);

    return overlays != NULL && (mano_fade_visible(&overlays->busy) ||
                                mano_fade_visible(&overlays->error));
}

void mano_play_navigation_open_return_confirmation(const mano_game_t *game,
                                                   const mano_frame_t *frame) {
    if (mano_game_active_play_room_const(game) == NULL) {
        return;
    }

    mano_game_close_play_layers(game);
    *mano_game_return_menu_confirm_open(game) = true;
    mano_play_navigation_clear_text_focus(frame);
}

void mano_play_navigation_draw_return_confirmation(const mano_game_t *game,
                                                   const mano_frame_t *frame,
                                                   bool interactive) {
    bool *open = mano_game_return_menu_confirm_open(game);
    float *alpha = mano_game_return_menu_confirm_alpha(game);
    const float target = *open ? 1.0F : 0.0F;

    const float step = mano_frame_metrics_dt(mano_frame_metrics_of(frame)) *
                       MANO_PLAY_RETURN_CONFIRMATION_SPEED;

    if (*alpha < target) {
        *alpha = fminf(target, *alpha + step);
    } else if (*alpha > target) {
        *alpha = fmaxf(target, *alpha - step);
    }

    if (*alpha <= 0.0F || mano_play_navigation_overlay_visible(game)) {
        return;
    }

    const bool replay =
        mano_recording_flow_playback(mano_game_recordings(game)) != NULL;

    const char *title =
        mano_play_tr(replay ? "playReplayReturnTitle" : "playReturnMenuTitle");

    const char *text = mano_play_tr(replay ? "playReplayReturnConfirm"
                                           : "playReturnMenuConfirm");

    const char *confirm =
        mano_play_tr(replay ? "commonConfirm" : "commonBackToMenu");

    const mano_card_dialog_action_t action = mano_cards_draw_package_modal(
        frame, *alpha, interactive && *open, title, strlen(title), text,
        strlen(text), confirm, strlen(confirm), true, false);

    if (!interactive) {
        return;
    }

    if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
        mano_play_view_close_return_menu_confirmation(game);
        mano_play_navigation_clear_text_focus(frame);
        play_leave(game);
    } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
        *open = false;
        mano_play_navigation_clear_text_focus(frame);
    }
}

void mano_play_navigation_handle_keys(const mano_game_t *game,
                                      const mano_frame_t *frame, bool blocked) {
    bool *open = mano_game_return_menu_confirm_open(game);
    float *alpha = mano_game_return_menu_confirm_alpha(game);
    const bool confirmation_visible = *open || *alpha > 0.0F;

    if (!blocked && *open) {
        if (mano_screen_consume_escape(frame)) {
            *open = false;
            mano_play_navigation_clear_text_focus(frame);
        }

        if (*open && play_consume_enter(frame)) {
            mano_play_view_close_return_menu_confirmation(game);
            mano_play_navigation_clear_text_focus(frame);
            play_leave(game);
        }
    } else if (!blocked && !confirmation_visible &&
               mano_screen_consume_escape(frame)) {
        if (mano_focus_state_text_focus_id(mano_frame_focus(frame)) != 0 ||
            mano_focus_state_focus_id(mano_frame_focus(frame)) ==
                mano_widget_key("play-chat", 9U)) {
            mano_play_navigation_clear_text_focus(frame);
        } else {
            mano_play_view_t *view = mano_game_play_view(game);

            if (view == NULL || !mano_play_view_on_action(view, game)) {
                mano_play_navigation_open_return_confirmation(game, frame);
            }
        }
    }
}
