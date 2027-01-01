#include "manotete/game/video/export_advance.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/encoder_worker.h"
#include "manotete/game/video/export_capture.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_teardown.h"
#include "manotete/game/video/timeline.h"

#define UPDATE_BUDGET_MS 8U
#define MIN_CAPTURE_HEIGHT 720
#define CAPTURE_WIDTH_AT_MIN 1280
#define CAPTURE_HEIGHT_AT_MIN 720

static void start_finishing(mano_video_export_job_state_t *state) {
    const int frames = state->frame_count > 0 ? state->frame_count : 1;

    const float ratio = state->pushed >= (size_t)state->frame_count
                            ? 0.99F
                            : (float)state->pushed / (float)frames;

    state->progress = ratio < 0.99F ? ratio : 0.99F;
    state->phase = MANO_VIDEO_EXPORT_PHASE_FINISHING;
    mano_video_encoder_worker_finish(state->encoder);
}

static mano_video_export_error_t
encoder_failure(const mano_video_export_job_state_t *state) {
    return mano_video_encoder_worker_unsupported(state->encoder)
               ? MANO_VIDEO_EXPORT_ERROR_ENCODER_UNAVAILABLE
               : MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED;
}

static bool start_rendering(mano_video_export_job_state_t *state,
                            mano_game_t *game) {
    if (state->audio.timeline.frame_count <= 0) {
        mano_video_export_job_fail_job(state, game,
                                       MANO_VIDEO_EXPORT_ERROR_EMPTY, NULL);

        return false;
    }

    // The real script state exposes no export_voice_durations field, so
    // preview line pacing falls back to the editor's own frame counters.
    mano_script_state_set_export_frame_rate(state->preview,
                                            state->chosen.frame_rate);

    mano_script_state_set_preview_typer_frames(state->preview, 0);
    mano_script_state_set_preview_voice_frames(state->preview, 0);
    mano_script_state_set_preview_delay_frames(state->preview, 0);
    mano_script_state_set_preview_timer(state->preview, 0.0F);
    mano_script_state_set_has_played_token(state->preview, false);
    mano_script_state_set_played_token_value(state->preview, 0U);

    state->frame_count = state->audio.timeline.frame_count;
    state->frame_rate = state->chosen.frame_rate;
    state->output_width = state->chosen.width;
    state->output_height = state->chosen.height;

    if (state->output_height < MIN_CAPTURE_HEIGHT) {
        state->capture_width = CAPTURE_WIDTH_AT_MIN;
        state->capture_height = CAPTURE_HEIGHT_AT_MIN;
    } else {
        state->capture_width = state->output_width;
        state->capture_height = state->output_height;
    }

    state->encoder = mano_video_encoder_worker_create();

    if (state->encoder == NULL) {
        mano_video_export_job_fail_job(
            state, game, MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED, NULL);

        return false;
    }

    const mano_video_encode_settings_t settings = {
        .path = state->chosen.path,
        .pcm_path = state->plan.pcm_path,
        .width = state->output_width,
        .height = state->output_height,
        .frame_rate = state->frame_rate,
    };

    state->gpu = mano_game_gpu(game);

    if (state->gpu == NULL ||
        !mano_renderer_capture_begin(state->gpu,
                                     (mano_pixel_size_t){
                                         .width = state->capture_width,
                                         .height = state->capture_height,
                                     })) {
        mano_video_export_job_fail_job(
            state, game, MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED, NULL);

        return false;
    }

    state->capture_active = true;

    if (!mano_video_encoder_worker_start(state->encoder, &settings)) {
        mano_video_export_job_fail_job(
            state, game, MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED, NULL);

        return false;
    }

    state->progress = 0.0F;
    state->phase = MANO_VIDEO_EXPORT_PHASE_RENDERING;
    return true;
}

static mano_video_export_phase_t
advance_preparing(mano_video_export_job_state_t *state, mano_game_t *game) {
    if (!atomic_load(&state->audio_finished)) {
        return state->phase;
    }

    if (state->audio_thread != NULL) {
        SDL_WaitThread(state->audio_thread, NULL);
        state->audio_thread = NULL;
    }

    if (!state->audio.ok) {
        mano_video_export_error_t cause = MANO_VIDEO_EXPORT_ERROR_AUDIO_FAILED;

        if (state->audio.cancelled) {
            cause = MANO_VIDEO_EXPORT_ERROR_NONE;
        } else if (state->audio.write_failed) {
            cause = MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED;
        }

        mano_video_export_job_fail_job(state, game, cause, NULL);

        state->phase = state->audio.cancelled
                           ? MANO_VIDEO_EXPORT_PHASE_CANCELLED
                           : MANO_VIDEO_EXPORT_PHASE_FAILED;

        return state->phase;
    }

    if (!state->assets_ready) {
        state->assets_ready = mano_script_editor_host_ready(
            mano_game_script_ui(game),
            mano_script_state_preview_assets(state->preview));

        if (!state->assets_ready) {
            return state->phase;
        }
    }

    (void)start_rendering(state, game);
    return state->phase;
}

static bool capture_push_frame(mano_video_export_job_state_t *state,
                               mano_game_t *game) {
    if (!mano_video_export_job_render_frame(state, game)) {
        mano_video_export_job_fail_job(
            state, game, MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED, NULL);

        return false;
    }

    state->preview_ended = !state->preview->preview_active;

    uint8_t *frame = state->captured;
    const size_t size = state->captured_size;
    state->captured = NULL;
    state->captured_size = 0;
    state->captured_capacity = 0;

    if (!mano_video_encoder_worker_push(state->encoder, frame, size)) {
        free(frame);

        if (mano_video_encoder_worker_failed(state->encoder)) {
            mano_video_export_job_fail_job(state, game, encoder_failure(state),
                                           NULL);
        }

        return false;
    }

    ++state->pushed;

    const int frames = state->frame_count > 0 ? state->frame_count : 1;
    const float ratio = (float)state->pushed / (float)frames;
    state->progress = ratio < 0.99F ? ratio : 0.99F;
    return true;
}

static mano_video_export_phase_t
advance_rendering(mano_video_export_job_state_t *state, mano_game_t *game,
                  uint64_t started_ms) {
    if (mano_video_encoder_worker_failed(state->encoder)) {
        mano_video_export_job_fail_job(state, game, encoder_failure(state),
                                       NULL);

        return state->phase;
    }

    if ((size_t)state->pushed < (size_t)state->frame_count &&
        !state->preview_ended &&
        mano_video_encoder_worker_can_push(state->encoder) &&
        SDL_GetTicks() - started_ms < UPDATE_BUDGET_MS &&
        !capture_push_frame(state, game)) {
        return state->phase;
    }

    if (state->preview_ended ||
        (size_t)state->pushed >= (size_t)state->frame_count) {
        start_finishing(state);
    }

    return state->phase;
}

static mano_video_export_phase_t
advance_finishing(mano_video_export_job_state_t *state, mano_game_t *game) {
    if (!mano_video_encoder_worker_finished(state->encoder)) {
        const int frames = state->frame_count > 0 ? state->frame_count : 1;

        const float drained =
            (float)mano_video_encoder_worker_encoded(state->encoder) /
            (float)frames;

        state->progress =
            0.99F +
            (0.01F *
             (drained < 0.0F ? 0.0F : (drained > 1.0F ? 1.0F : drained)));

        return state->phase;
    }

    if (mano_video_encoder_worker_failed(state->encoder)) {
        mano_video_export_job_fail_job(state, game, encoder_failure(state),
                                       NULL);

        return state->phase;
    }

    mano_video_export_job_release_job(state, game);
    mano_video_encoder_worker_destroy(state->encoder);
    state->encoder = NULL;
    state->progress = 1.0F;
    state->phase = MANO_VIDEO_EXPORT_PHASE_DONE;
    return state->phase;
}

mano_video_export_phase_t
mano_video_export_job_advance(mano_video_export_job_state_t *state,
                              const mano_game_t *game) {
    if (state == NULL) {
        return MANO_VIDEO_EXPORT_PHASE_IDLE;
    }

    if (atomic_load(&state->cancel_requested) &&
        state->phase != MANO_VIDEO_EXPORT_PHASE_IDLE &&
        state->phase != MANO_VIDEO_EXPORT_PHASE_CANCELLED &&
        state->phase != MANO_VIDEO_EXPORT_PHASE_FAILED &&
        state->phase != MANO_VIDEO_EXPORT_PHASE_DONE) {
        mano_video_export_job_cancel_job(state, game);
        return state->phase;
    }

    // Measured from the top of the update, so a phase transition that already
    // spent the frame's budget defers the first capture to the next frame.
    const uint64_t started_ms = SDL_GetTicks();

    switch (state->phase) {
    case MANO_VIDEO_EXPORT_PHASE_PREPARING:
        return advance_preparing(state, game);

    case MANO_VIDEO_EXPORT_PHASE_RENDERING:
        return advance_rendering(state, game, started_ms);

    case MANO_VIDEO_EXPORT_PHASE_FINISHING:
        return advance_finishing(state, game);

    default:
        return state->phase;
    }
}
