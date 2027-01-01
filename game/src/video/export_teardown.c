#include "manotete/game/video/export_teardown.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file_io.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/encoder_worker.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_teardown.h"
#include "manotete/game/video/view_swap.h"

void mano_video_export_job_state_init(mano_video_export_job_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(state, 0, sizeof(*state));
    state->phase = MANO_VIDEO_EXPORT_PHASE_IDLE;
    state->failure = MANO_VIDEO_EXPORT_ERROR_NONE;
    state->frame_rate = 30;
    atomic_init(&state->audio_finished, false);
    atomic_init(&state->cancel_requested, false);
    atomic_init(&state->audio.progress, 0.0F);
}

mano_status_t mano_video_export_job_state_set_text(char **slot,
                                                   const char *text,
                                                   size_t text_size) {
    return mano_play_set_text(slot, text, text_size);
}

void mano_video_export_job_state_destroy(mano_video_export_job_state_t *state) {
    if (state == NULL) {
        return;
    }

    if (state->audio_thread != NULL) {
        SDL_WaitThread(state->audio_thread, NULL);
        state->audio_thread = NULL;
    }

    if (state->capture_active && state->gpu != NULL) {
        mano_renderer_capture_end(state->gpu);
    }

    state->capture_active = false;
    mano_video_encoder_worker_destroy(state->encoder);
    state->encoder = NULL;

    if (state->preview != NULL) {
        mano_script_state_destroy(state->preview);
        free(state->preview);
        state->preview = NULL;
    }

    free(state->captured);
    free(state->failure_path);
    free(state->failure_detail);
    free(state->chosen.path);
    mano_video_export_plan_destroy(&state->plan);
    mano_video_audio_result_destroy(&state->audio);
    memset(state, 0, sizeof(*state));
}

void mano_video_export_job_remove_pcm(mano_video_export_job_state_t *state) {
    if (state == NULL || state->pcm_removed || state->plan.pcm_path == NULL) {
        return;
    }

    (void)mano_file_io_remove_quiet(state->plan.pcm_path,
                                    strlen(state->plan.pcm_path));

    state->pcm_removed = true;
}

void mano_video_export_job_release_capture(
    mano_video_export_job_state_t *state) {
    if (state == NULL) {
        return;
    }

    if (state->capture_active && state->gpu != NULL) {
        mano_renderer_capture_end(state->gpu);
    }

    state->capture_active = false;
}

void mano_video_export_job_end_preview(mano_video_export_job_state_t *state,
                                       const mano_game_t *game) {
    if (state == NULL || state->preview == NULL ||
        !mano_script_state_preview_active(state->preview)) {
        return;
    }

    mano_video_view_swap_t *swap =
        mano_video_view_swap_create(game, &state->preview);

    if (swap == NULL) {
        return;
    }

    mano_script_editor_host_end_preview(mano_game_script_ui(game));
    mano_video_view_swap_destroy(swap);
}

bool mano_video_export_job_teardown(mano_video_export_job_state_t *state,
                                    const mano_game_t *game,
                                    const mano_video_teardown_steps_t *steps) {
    if (state == NULL || steps == NULL) {
        return false;
    }

    mano_video_export_job_release_capture(state);

    if (steps->end_preview && game != NULL) {
        mano_video_export_job_end_preview(state, game);
    }

    if (state->audio_thread != NULL) {
        if (steps->wait_audio && !atomic_load(&state->audio_finished)) {
            return false;
        }

        SDL_WaitThread(state->audio_thread, NULL);
        state->audio_thread = NULL;
    }

    if (state->encoder != NULL && steps->cancel_encoder) {
        mano_video_encoder_worker_cancel(state->encoder);

        if (steps->reset_encoder) {
            mano_video_encoder_worker_destroy(state->encoder);
            state->encoder = NULL;
        }
    }

    mano_video_export_job_remove_pcm(state);
    return true;
}

void mano_video_export_job_release_job(mano_video_export_job_state_t *state,
                                       const mano_game_t *game) {
    const mano_video_teardown_steps_t steps = {.end_preview = true};
    (void)mano_video_export_job_teardown(state, game, &steps);
}

void mano_video_export_job_fail_job(mano_video_export_job_state_t *state,
                                    const mano_game_t *game,
                                    mano_video_export_error_t cause,
                                    const char *detail) {
    if (state == NULL) {
        return;
    }

    atomic_store(&state->cancel_requested, true);

    const mano_video_teardown_steps_t steps = {
        .end_preview = true,
        .cancel_encoder = true,
        .reset_encoder = true,
    };

    (void)mano_video_export_job_teardown(state, game, &steps);

    state->failure = cause;

    (void)mano_video_export_job_state_set_text(
        &state->failure_path, state->chosen.path,
        state->chosen.path != NULL ? strlen(state->chosen.path) : 0U);

    (void)mano_video_export_job_state_set_text(
        &state->failure_detail, detail, detail != NULL ? strlen(detail) : 0U);

    if ((cause == MANO_VIDEO_EXPORT_ERROR_AUDIO_FAILED ||
         cause == MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED) &&
        state->audio.error != NULL && state->audio.error[0] != '\0') {
        (void)mano_video_export_job_state_set_text(&state->failure_detail,
                                                   state->audio.error,
                                                   strlen(state->audio.error));
    }

    state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
}

bool mano_video_export_job_cancel_job(mano_video_export_job_state_t *state,
                                      const mano_game_t *game) {
    if (state == NULL) {
        return false;
    }

    atomic_store(&state->cancel_requested, true);

    const mano_video_teardown_steps_t steps = {
        .end_preview = true,
        .wait_audio = true,
        .cancel_encoder = true,
        .reset_encoder = true,
    };

    if (!mano_video_export_job_teardown(state, game, &steps)) {
        return false;
    }

    state->phase = MANO_VIDEO_EXPORT_PHASE_CANCELLED;
    return true;
}

void mano_video_export_job_abandon_job(mano_video_export_job_state_t *state) {
    if (state == NULL) {
        return;
    }

    atomic_store(&state->cancel_requested, true);
    const mano_video_teardown_steps_t steps = {.cancel_encoder = true};
    (void)mano_video_export_job_teardown(state, NULL, &steps);
}
