#ifndef MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_TYPES_H
#define MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_TYPES_H

#include <stddef.h>

#include "manotete/game/video/timeline_types.h"

typedef enum mano_video_fade_state {
    MANO_VIDEO_FADE_NONE = 0,
    MANO_VIDEO_FADE_IN,
    MANO_VIDEO_FADE_OUT,
} mano_video_fade_state_t;

typedef enum mano_video_walk_step {
    MANO_VIDEO_WALK_REPEAT = 0,
    MANO_VIDEO_WALK_LAST,
} mano_video_walk_step_t;

/// Plan, output timeline and pacing values for one line scheduler walk.
typedef struct mano_video_export_timeline_walk_config {
    const mano_video_export_plan_t *plan;
    const double *voice_seconds;
    size_t voice_seconds_count;
    mano_video_export_timeline_t *timeline;
    int frame_rate;
    double seconds_per_frame;
    int fade_in_frames;
    int fade_out_frames;
    int delay_frames;
} mano_video_export_timeline_walk_config_t;

#endif // MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_TYPES_H
