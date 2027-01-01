#ifndef MANO_GAME_VIDEO_EXPORT_TEARDOWN_H
#define MANO_GAME_VIDEO_EXPORT_TEARDOWN_H

#include <stdbool.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

void mano_video_export_job_remove_pcm(mano_video_export_job_state_t *state);

void mano_video_export_job_release_capture(
    mano_video_export_job_state_t *state);

void mano_video_export_job_end_preview(mano_video_export_job_state_t *state,
                                       const mano_game_t *game);

bool mano_video_export_job_teardown(mano_video_export_job_state_t *state,
                                    const mano_game_t *game,
                                    const mano_video_teardown_steps_t *steps);

void mano_video_export_job_release_job(mano_video_export_job_state_t *state,
                                       const mano_game_t *game);

void mano_video_export_job_fail_job(mano_video_export_job_state_t *state,
                                    const mano_game_t *game,
                                    mano_video_export_error_t cause,
                                    const char *detail);

bool mano_video_export_job_cancel_job(mano_video_export_job_state_t *state,
                                      const mano_game_t *game);

void mano_video_export_job_abandon_job(mano_video_export_job_state_t *state);

#endif // MANO_GAME_VIDEO_EXPORT_TEARDOWN_H
