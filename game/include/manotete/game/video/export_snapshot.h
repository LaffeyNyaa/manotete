#ifndef MANO_GAME_VIDEO_EXPORT_SNAPSHOT_H
#define MANO_GAME_VIDEO_EXPORT_SNAPSHOT_H

#include "manotete/engine/core/status.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

/// Builds a unique hidden staging path for the interleaved PCM, so two running
/// exports never overwrite each other's soundtrack.
mano_status_t mano_video_export_job_make_pcm_path(char **out);

/// Snapshots the script data and resolves its voice and music paths into the
/// state's export plan.
mano_status_t
mano_video_export_job_snapshot_plan(mano_video_export_job_state_t *state,
                                    const mano_game_t *game);

#endif // MANO_GAME_VIDEO_EXPORT_SNAPSHOT_H
