#ifndef MANO_GAME_VIDEO_EXPORT_CAPTURE_H
#define MANO_GAME_VIDEO_EXPORT_CAPTURE_H

#include <stdbool.h>

#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

/// Renders one offscreen frame of the script preview into `state->captured`,
/// downscaling to the chosen output size when the capture target is larger.
bool mano_video_export_job_render_frame(mano_video_export_job_state_t *state,
                                        const mano_game_t *game);

#endif // MANO_GAME_VIDEO_EXPORT_CAPTURE_H
