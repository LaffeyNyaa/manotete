#ifndef MANO_GAME_VIDEO_TIMELINE_H
#define MANO_GAME_VIDEO_TIMELINE_H

#include <stddef.h>

#include "manotete/game/video/timeline_types.h"

/// Computes start times and the frame count from the plan and the decoded
/// voice durations. Pure, so the pacing tests run without audio devices.
mano_video_export_timeline_t
mano_video_build_export_timeline(const mano_video_export_plan_t *plan,
                                 const double *voice_seconds,
                                 size_t voice_seconds_count);

#endif // MANO_GAME_VIDEO_TIMELINE_H
