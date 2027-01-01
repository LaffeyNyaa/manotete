#include "manotete/game/video/export_job.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/video/encoder.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_advance.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_snapshot.h"
#include "manotete/game/video/export_teardown.h"
#include "manotete/game/video/soundtrack_renderer.h"
#include "manotete/game/video/view_swap.h"

#include "locales_embedded.h"

struct mano_video_export_job {
    mano_video_export_job_state_t state;
};

static int audio_worker(void *context) {
    mano_video_export_job_state_t *state = context;

    const mano_status_t status = mano_video_soundtrack_renderer_render(
        &state->plan, &state->audio, &state->cancel_requested);

    if (status != MANO_OK && !state->audio.cancelled) {
        state->audio.ok = false;
        state->audio.cancelled = false;

        const mano_locale_t *locale = mano_locale_instance();
        const char *key = mano_i18n_embedded_key_exportAudioWorkerFailed;
        const char *message = mano_locale_tr(locale, key, strlen(key));

        (void)mano_play_set_text(&state->audio.error, message,
                                 message != NULL ? strlen(message) : 0U);
    }

    atomic_store(&state->audio_finished, true);
    return 0;
}

static bool start_audio(mano_video_export_job_state_t *state) {
    state->audio_thread =
        SDL_CreateThread(audio_worker, "mano-export-audio", state);

    return state->audio_thread != NULL;
}

mano_video_export_job_t *mano_video_export_job_create(void) {
    mano_video_export_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return NULL;
    }

    mano_video_export_job_state_init(&job->state);
    return job;
}

void mano_video_export_job_destroy(mano_video_export_job_t *job) {
    if (job == NULL) {
        return;
    }

    mano_video_export_job_abandon_job(&job->state);
    mano_video_export_job_state_destroy(&job->state);
    free(job);
}

bool mano_video_export_job_supported(void) { return mano_encoder_available(); }

void mano_video_export_job_start(mano_video_export_job_t *job,
                                 const mano_game_t *game,
                                 const mano_video_export_settings_t *chosen) {
    if (job == NULL || game == NULL || chosen == NULL) {
        return;
    }

    mano_video_export_job_state_t *state = &job->state;

    if (state->phase != MANO_VIDEO_EXPORT_PHASE_IDLE) {
        return;
    }

    atomic_store(&state->cancel_requested, false);
    free(state->chosen.path);
    state->chosen.path = NULL;
    state->chosen.width = chosen->width;
    state->chosen.height = chosen->height;
    state->chosen.frame_rate = chosen->frame_rate;

    const bool has_path = chosen->path != NULL && chosen->path[0] != '\0';

    if (mano_play_set_text(&state->chosen.path, chosen->path,
                           chosen->path != NULL ? strlen(chosen->path) : 0U) !=
        MANO_OK) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    (void)mano_video_export_job_state_set_text(
        &state->failure_path, state->chosen.path, strlen(state->chosen.path));

    if (mano_game_script_view(game) == NULL || !has_path ||
        chosen->frame_rate <= 0 || chosen->width <= 0 || chosen->height <= 0) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    const mano_status_t status =
        mano_video_export_job_snapshot_plan(state, game);

    if (status != MANO_OK) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    if (state->plan.lines.count == 0U) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    state->preview = calloc(1U, sizeof(*state->preview));

    if (state->preview == NULL) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    mano_script_state_reset(state->preview);
    mano_script_state_set_export_mode(state->preview, true);
    state->phase = MANO_VIDEO_EXPORT_PHASE_PREPARING;
    state->progress = 0.0F;

    {
        mano_video_view_swap_t *swap =
            mano_video_view_swap_create(game, &state->preview);

        if (swap != NULL) {
            mano_script_editor_host_begin_preview(mano_game_script_ui(game),
                                                  false);

            mano_video_view_swap_destroy(swap);
        }
    }

    if (!mano_script_state_preview_active(state->preview)) {
        state->failure = MANO_VIDEO_EXPORT_ERROR_EMPTY;
        state->phase = MANO_VIDEO_EXPORT_PHASE_FAILED;
        return;
    }

    if (!start_audio(state)) {
        mano_video_export_job_fail_job(state, game,
                                       MANO_VIDEO_EXPORT_ERROR_AUDIO_FAILED,
                                       "cannot start export audio worker");
    }
}

mano_video_export_phase_t
mano_video_export_job_update(mano_video_export_job_t *job,
                             const mano_game_t *game) {
    if (job == NULL) {
        return MANO_VIDEO_EXPORT_PHASE_IDLE;
    }

    mano_video_export_job_state_t *state = &job->state;

    if (state->phase == MANO_VIDEO_EXPORT_PHASE_IDLE ||
        state->phase == MANO_VIDEO_EXPORT_PHASE_DONE ||
        state->phase == MANO_VIDEO_EXPORT_PHASE_FAILED ||
        state->phase == MANO_VIDEO_EXPORT_PHASE_CANCELLED) {
        return state->phase;
    }

    return mano_video_export_job_advance(state, game);
}

void mano_video_export_job_cancel(mano_video_export_job_t *job) {
    if (job != NULL) {
        atomic_store(&job->state.cancel_requested, true);
    }
}

mano_video_export_phase_t
mano_video_export_job_phase(const mano_video_export_job_t *job) {
    return job != NULL ? job->state.phase : MANO_VIDEO_EXPORT_PHASE_IDLE;
}

float mano_video_export_job_audio_progress(const mano_video_export_job_t *job) {
    if (job == NULL) {
        return 0.0F;
    }

    const mano_video_export_job_state_t *state = &job->state;

    if (state->phase != MANO_VIDEO_EXPORT_PHASE_PREPARING) {
        return 1.0F;
    }

    const float mixed =
        atomic_load_explicit(&state->audio.progress, memory_order_relaxed);

    // The preview textures upload between the mix and the first captured
    // frame, so the last tenth of the share waits for that upload.
    return state->assets_ready ? mixed : (mixed < 0.9F ? mixed : 0.9F);
}

float mano_video_export_job_progress(const mano_video_export_job_t *job) {
    return job != NULL ? job->state.progress : 0.0F;
}

const mano_video_export_settings_t *
mano_video_export_job_chosen(const mano_video_export_job_t *job) {
    return job != NULL ? &job->state.chosen : NULL;
}

mano_video_export_error_t
mano_video_export_job_error(const mano_video_export_job_t *job) {
    return job != NULL ? job->state.failure : MANO_VIDEO_EXPORT_ERROR_NONE;
}

const char *
mano_video_export_job_error_path(const mano_video_export_job_t *job) {
    return job != NULL && job->state.failure_path != NULL
               ? job->state.failure_path
               : "";
}

const char *
mano_video_export_job_error_detail(const mano_video_export_job_t *job) {
    return job != NULL && job->state.failure_detail != NULL
               ? job->state.failure_detail
               : "";
}
