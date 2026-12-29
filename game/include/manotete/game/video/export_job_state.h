#ifndef MANO_GAME_VIDEO_EXPORT_JOB_STATE_H
#define MANO_GAME_VIDEO_EXPORT_JOB_STATE_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/ui/state_script.h"
#include "manotete/game/video/encoder_worker.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/timeline.h"

/// Everything one running export owns; the free functions that drive it are
/// split across the module's sources. Text and buffers are owned by the state
/// and released by `mano_video_export_job_state_destroy`.
typedef struct mano_video_export_job_state {
    mano_script_state_t *preview;
    mano_video_encoder_worker_t *encoder;
    mano_renderer_t *gpu;
    size_t pushed;
    SDL_Thread *audio_thread;
    uint8_t *captured;
    size_t captured_size;
    size_t captured_capacity;
    char *failure_path;
    char *failure_detail;
    mano_video_export_settings_t chosen;
    mano_video_export_plan_t plan;
    mano_video_audio_result_t audio;
    mano_video_export_phase_t phase;
    mano_video_export_error_t failure;
    float progress;
    int capture_width;
    int capture_height;
    int output_width;
    int output_height;
    int frame_rate;
    int frame_count;
    bool assets_ready;
    _Atomic bool audio_finished;
    _Atomic bool cancel_requested;
    bool capture_active;
    bool preview_ended;
    bool pcm_removed;
} mano_video_export_job_state_t;

/// Initializes an idle state.
void mano_video_export_job_state_init(mano_video_export_job_state_t *state);

/// Releases every text, buffer and sub-object owned by `state`.
void mano_video_export_job_state_destroy(mano_video_export_job_state_t *state);

/// Sets the state's owned text slot, replacing any previous value.
/// @return OK, or ERR_ALLOC.
mano_status_t mano_video_export_job_state_set_text(char **slot,
                                                   const char *text,
                                                   size_t text_size);

#endif // MANO_GAME_VIDEO_EXPORT_JOB_STATE_H
