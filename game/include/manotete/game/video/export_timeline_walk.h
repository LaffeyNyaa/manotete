#ifndef MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_H
#define MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_H

#include <stddef.h>

#include "manotete/game/video/export_timeline_walk_types.h"

/// The per-frame walk of the line scheduler: every field is the state one frame
/// advances, split so each rule reads on its own.
typedef struct mano_video_export_timeline_walk
    mano_video_export_timeline_walk_t;

/// Creates a walk from `config`; release it with
/// `mano_video_export_timeline_walk_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_export_timeline_walk_t *mano_video_export_timeline_walk_create(
    const mano_video_export_timeline_walk_config_t *config);

/// Releases `walk`; NULL is a no-op.
void mano_video_export_timeline_walk_destroy(
    mano_video_export_timeline_walk_t *walk);

/// Runs the scheduler and returns the number of frames the whole plan occupies.
int mano_video_export_timeline_walk_run(
    mano_video_export_timeline_walk_t *walk);

/// @return Seconds per frame derived from the plan's frame rate.
double mano_video_export_timeline_walk_seconds_per_frame(
    const mano_video_export_timeline_walk_t *walk);

#endif // MANO_GAME_VIDEO_EXPORT_TIMELINE_WALK_H
