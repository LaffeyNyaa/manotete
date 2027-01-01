#include "manotete/game/ui/overlay.h"

#include <stdlib.h>

#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/menu_background.h"
#include "manotete/game/ui/menu_background_subtitle.h"
#include "manotete/game/ui/overlay_drawer.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/ui/state_script.h"

typedef struct mano_overlay_hud_job {
    mano_game_t *game;
    mano_overlay_state_t *state;
} mano_overlay_hud_job_t;

typedef struct mano_overlay_subtitle_job {
    mano_frame_t *frame;
    const mano_menu_subtitle_t *subtitle;
} mano_overlay_subtitle_job_t;

typedef struct mano_overlay_popup_job {
    mano_game_t *game;
    mano_overlay_state_t *state;
    bool interactive;
    bool progress;
} mano_overlay_popup_job_t;

static void mano_overlay_draw_hud_layer(void *userdata) {
    mano_overlay_hud_job_t *job = userdata;
    mano_overlay_drawer_draw_hud(job->game, job->state);
    free(job);
}

static void mano_overlay_draw_subtitle_layer(void *userdata) {
    mano_overlay_subtitle_job_t *job = userdata;
    mano_menu_subtitle_draw(job->frame, job->subtitle);
    free(job);
}

static void mano_overlay_draw_popup_layer(void *userdata) {
    mano_overlay_popup_job_t *job = userdata;

    if (job->progress) {
        mano_script_work_host_draw_progress(
            mano_game_script_work_ui(job->game));
    } else if (mano_fade_visible(&job->state->busy)) {
        mano_overlay_drawer_draw_busy(job->game, job->state);
    } else if (mano_fade_visible(&job->state->error)) {
        mano_overlay_drawer_draw_error(job->game, job->state, job->interactive);
    }

    free(job);
}

static bool mano_overlay_queue_popup(const mano_frame_t *frame,
                                     mano_game_t *game,
                                     mano_overlay_state_t *state,
                                     bool interactive, bool progress) {
    mano_overlay_popup_job_t *job = malloc(sizeof(*job));

    if (job == NULL) {
        return false;
    }

    *job = (mano_overlay_popup_job_t){.game = game,
                                      .state = state,
                                      .interactive = interactive,
                                      .progress = progress};

    mano_deferred_layers_queue_popup(mano_frame_deferred(frame),
                                     mano_overlay_draw_popup_layer, job);

    return true;
}

bool mano_overlay_blocking(const mano_game_t *game) {
    /* A dialog that is still fading out keeps the screen below
       non-interactive too, or a click would pass through the translucent
       panel. */
    const mano_overlay_state_t *state = mano_game_overlays(game);

    if (state != NULL &&
        (mano_fade_visible(&state->busy) || mano_fade_visible(&state->error))) {
        return true;
    }

    const mano_package_flow_t *packages =
        mano_game_packages((mano_game_t *)game);

    const mano_script_state_t *script = mano_game_script_view(game);

    return mano_game_import_job(game) != NULL ||
           (packages != NULL && (mano_package_flow_busy(packages) ||
                                 mano_package_flow_export_busy(packages))) ||
           mano_dialog_host_error_open(
               mano_game_dialogs((mano_game_t *)game)) ||
           (script != NULL && script->video_export.job != NULL);
}

void mano_screen_host_draw_overlays(const mano_screen_host_t *host) {
    mano_game_t *game = mano_screen_host_owner(host);
    mano_overlay_state_t **slot = mano_game_overlays_slot(game);

    if (*slot == NULL) {
        *slot = calloc(1U, sizeof(**slot));

        if (*slot == NULL) {
            return;
        }

        mano_overlay_state_init(*slot);
    }

    mano_overlay_state_t *state = *slot;
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_deferred_layers_t *layers = mano_frame_deferred(frame);

    mano_overlay_hud_job_t *hud = malloc(sizeof(*hud));

    if (hud != NULL) {
        *hud = (mano_overlay_hud_job_t){.game = game, .state = state};

        mano_deferred_layers_queue_readout(layers, mano_overlay_draw_hud_layer,
                                           hud);
    }

    mano_menu_background_t *background =
        mano_menu_backdrop_current(mano_game_backdrop(game));

    if (background != NULL &&
        mano_game_current_screen(game) != MANO_SCREEN_REPLAY) {
        const mano_menu_subtitle_t *subtitle =
            mano_menu_background_subtitle(background);

        if (subtitle != NULL && subtitle->shown) {
            mano_overlay_subtitle_job_t *job = malloc(sizeof(*job));

            if (job != NULL) {
                *job = (mano_overlay_subtitle_job_t){.frame = frame,
                                                     .subtitle = subtitle};

                mano_deferred_layers_queue_readout(
                    layers, mano_overlay_draw_subtitle_layer, job);
            }
        }
    }

    const mano_package_flow_t *packages = mano_game_packages(game);

    const bool busy =
        mano_game_import_job(game) != NULL ||
        (packages != NULL && (mano_package_flow_busy(packages) ||
                              mano_package_flow_export_busy(packages)));

    const bool error =
        !busy && mano_dialog_host_error_open(mano_game_dialogs(game));

    mano_overlay_state_latch_busy_kind(
        state, busy,
        packages != NULL && mano_package_flow_export_busy(packages));

    mano_fade_sync(&state->busy, busy);
    mano_fade_sync(&state->error, error);
    mano_screen_advance_fade(frame, &state->busy);
    mano_screen_advance_fade(frame, &state->error);

    if (mano_error_dialog_idle(
            mano_dialog_host_error_open(mano_game_dialogs(game)),
            &state->error)) {
        free(state->error_title);
        free(state->error_message);
        state->error_title = NULL;
        state->error_message = NULL;

        if (state->error_queue_count > 0U) {
            state->error_title = state->error_queue[0].title;
            state->error_message = state->error_queue[0].message;

            for (size_t i = 1U; i < state->error_queue_count; ++i) {
                state->error_queue[i - 1U] = state->error_queue[i];
            }

            --state->error_queue_count;
            mano_dialog_host_set_error_open(mano_game_dialogs(game), true);
        }
    }

    if (mano_fade_visible(&state->busy)) {
        (void)mano_overlay_queue_popup(frame, game, state, true, false);
    } else if (mano_fade_visible(&state->error)) {
        (void)mano_overlay_queue_popup(frame, game, state, error, false);
    }

    const mano_script_state_t *script = mano_game_script_view(game);

    if (script != NULL && script->video_export.job != NULL) {
        (void)mano_overlay_queue_popup(frame, game, state, true, true);
    }
}
