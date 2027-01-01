#ifndef MANO_GAME_VIDEO_EXPORT_ADVANCE_H
#define MANO_GAME_VIDEO_EXPORT_ADVANCE_H

#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

/// Advances preparation, offscreen frame capture or audio/encoder draining by
/// one frame.
mano_video_export_phase_t
mano_video_export_job_advance(mano_video_export_job_state_t *state,
                              const mano_game_t *game);

#endif // MANO_GAME_VIDEO_EXPORT_ADVANCE_H
