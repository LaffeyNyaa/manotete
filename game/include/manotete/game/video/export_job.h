#ifndef MANO_GAME_VIDEO_EXPORT_JOB_H
#define MANO_GAME_VIDEO_EXPORT_JOB_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/video/export_job_types.h"
#include "manotete/game/video/timeline_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_video_export_job mano_video_export_job_t;

/// @return True when this platform can encode an MP4.
bool mano_video_export_job_supported(void);

/// Creates an idle export job; release it with `mano_video_export_job_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_export_job_t *mano_video_export_job_create(void);

/// Cancels any running work and releases `job`; NULL is a no-op.
void mano_video_export_job_destroy(mano_video_export_job_t *job);

/// Snapshots the script data and starts the audio worker and the offscreen
/// preview; call once when the user confirms the settings.
void mano_video_export_job_start(mano_video_export_job_t *job,
                                 const mano_game_t *game,
                                 const mano_video_export_settings_t *chosen);

/// Advances preparation, renders a bounded number of offscreen frames and
/// polls the encoder; call every frame while the job is alive.
/// @return The phase after this update.
mano_video_export_phase_t
mano_video_export_job_update(mano_video_export_job_t *job,
                             const mano_game_t *game);

/// Requests cancellation; updates stop the capture at once and join the
/// workers once their current block lets go.
void mano_video_export_job_cancel(mano_video_export_job_t *job);

mano_video_export_phase_t
mano_video_export_job_phase(const mano_video_export_job_t *job);

/// @return 0 to 1 while rendering and finishing.
float mano_video_export_job_progress(const mano_video_export_job_t *job);

/// @return Fraction of the soundtrack preparation completed, 0 to 1; stays 1
/// after preparing.
float mano_video_export_job_audio_progress(const mano_video_export_job_t *job);

/// @return The chosen settings, borrowed from the job.
const mano_video_export_settings_t *
mano_video_export_job_chosen(const mano_video_export_job_t *job);

mano_video_export_error_t
mano_video_export_job_error(const mano_video_export_job_t *job);

/// @return The output path the failure belongs to, empty until `start`.
const char *
mano_video_export_job_error_path(const mano_video_export_job_t *job);

/// @return Worker detail recorded with the failure, empty when none.
const char *
mano_video_export_job_error_detail(const mano_video_export_job_t *job);

#endif // MANO_GAME_VIDEO_EXPORT_JOB_H
