#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_navigation.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

static bool play_native_dialog_open(const mano_game_t *game) {
    const mano_dialog_host_t *dialogs = mano_game_dialogs((mano_game_t *)game);

    if (dialogs == NULL || mano_dialog_host_mutex(dialogs) == NULL) {
        return false;
    }

    SDL_LockMutex(mano_dialog_host_mutex(dialogs));

    const bool open =
        mano_dialog_host_active_kind(dialogs) != MANO_DIALOG_KIND_NONE;

    SDL_UnlockMutex(mano_dialog_host_mutex(dialogs));
    return open;
}

static bool play_navigation_blocked(mano_game_t *game, mano_frame_t *frame) {
    return mano_focus_state_blocked(mano_frame_focus(frame)) ||
           play_native_dialog_open(game) ||
           mano_play_navigation_overlay_visible(game);
}

static void play_confirmation_popup(void *userdata) {
    mano_play_confirmation_popup_t *args =
        (mano_play_confirmation_popup_t *)userdata;

    mano_play_navigation_draw_return_confirmation(args->game, args->frame,
                                                  args->interactive);
}

void mano_play_view_send_play_chat(mano_play_view_t *view,
                                   const mano_game_t *game) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (driver == NULL || mano_play_chat_blocked(view) ||
        state->chat.size == 0U ||
        mano_utf8_count(mano_play_text_cstr(&state->chat), state->chat.size) >
            MANO_PLAY_CHAT_MAX_CHARACTERS ||
        !mano_play_driver_can_speak(driver)) {
        return;
    }

    mano_play_driver_submit_chat(driver, mano_play_text_cstr(&state->chat),
                                 state->chat.size, state->tone);

    mano_play_text_clear(&state->chat);
}

static void play_begin_frame(mano_play_view_t *view, mano_game_t *game,
                             mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const bool script_active = room->script.active;
    const bool room_admin = room->admin_logged;

    // A playback strips every layer and any half-typed line from the room's
    // players, because the script owns the room until it ends.
    if (script_active && !state->script_panel.stage_live) {
        (void)mano_game_close_play_layers(game);
        mano_play_text_clear(&state->chat);
        mano_play_navigation_clear_text_focus(frame);

        const mano_play_driver_t *active =
            mano_game_active_play_driver_const(game);

        const mano_play_room_driver_t *driver =
            mano_play_driver_as_room_driver(active);

        if (driver != NULL && mano_play_room_driver_script_available(driver) &&
            room_admin) {
            state->script_panel.open = true;
        }
    }

    state->script_panel.stage_live = script_active;

    mano_play_view_update(view,
                          mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
}

static bool play_return_confirmation_visible(mano_game_t *game) {
    return *mano_game_return_menu_confirm_open(game) ||
           *mano_game_return_menu_confirm_alpha(game) > 0.0F;
}

static void play_drop_layers(mano_game_t *game, mano_frame_t *frame) {
    if (*mano_game_return_menu_confirm_open(game)) {
        (void)mano_game_close_play_layers(game);
        mano_play_navigation_clear_text_focus(frame);
    }
}

// The replay reveal keeps the stage black until the playback finished loading
// and its fade completed, so the picture never shows a half-loaded frame.
static void play_draw_reveal_cover(mano_game_t *game, mano_frame_t *frame) {
    const mano_recording_flow_t *recordings = mano_game_recordings(game);

    if (recordings == NULL) {
        return;
    }

    const mano_playback_t *playback = mano_recording_flow_playback(recordings);

    const float cover = mano_playback_reveal(playback);

    if (cover <= 0.0F) {
        return;
    }

    const mano_color_t black = {0, 0, 0, (uint8_t)(cover * 255.0F)};

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), black);
}

static void play_draw_frame_layers(mano_play_view_t *view, mano_game_t *game,
                                   mano_frame_t *frame, bool blocked,
                                   bool script_active) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    play_drop_layers(game, frame);

    if (mano_game_active_play_room_const(game) != NULL) {
        mano_input_block_t *guard = NULL;

        if (play_return_confirmation_visible(game)) {
            guard = mano_input_block_create(frame);
        }

        mano_play_view_draw_play_stage(view, game, frame);
        play_draw_reveal_cover(game, frame);
        mano_play_view_draw_items_showcase(view, game, frame);
        mano_play_view_draw_play_menus(view, game, frame);
        mano_input_block_destroy(guard);
    }

    play_drop_layers(game, frame);

    if (mano_game_active_play_room_const(game) != NULL) {
        mano_input_block_t *guard = NULL;

        if (play_return_confirmation_visible(game)) {
            guard = mano_input_block_create(frame);
        }

        mano_play_view_draw_play_panels(view, game, frame);
        mano_input_block_destroy(guard);
    }

    mano_play_view_draw_play_notices(view, game, frame);

    const mano_play_driver_t *driver = mano_game_active_play_driver_const(game);

    if (!play_return_confirmation_visible(game) && !blocked && !script_active &&
        !mano_play_chat_blocked(view) && driver != NULL &&
        mano_play_driver_can_speak(driver) &&
        mano_screen_enter_pressed(frame)) {
        mano_play_view_send_play_chat(view, game);
    }

    if (play_return_confirmation_visible(game)) {
        state->confirmation_popup.game = game;
        state->confirmation_popup.frame = frame;

        state->confirmation_popup.interactive =
            *mano_game_return_menu_confirm_open(game) && !blocked;

        mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                         play_confirmation_popup,
                                         &state->confirmation_popup);
    }
}

void mano_play_view_draw(mano_play_view_t *view, const mano_game_t *game) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (frame == NULL || room == NULL) {
        return;
    }

    play_begin_frame(view, game, frame);

    mano_input_block_t *scene_guard = NULL;

    if (state->stage.transition.phase != MANO_PLAY_SCENE_FADE_NONE) {
        scene_guard = mano_input_block_create(frame);
    }

    const bool blocked = play_navigation_blocked(game, frame);
    mano_play_navigation_handle_keys(game, frame, blocked);
    play_draw_frame_layers(view, game, frame, blocked, room->script.active);
    mano_input_block_destroy(scene_guard);
}
