#ifndef MANO_GAME_VIDEO_SOUNDTRACK_RENDERER_H
#define MANO_GAME_VIDEO_SOUNDTRACK_RENDERER_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/video/timeline_types.h"

/// Streams the mixed export soundtrack into a temporary PCM file and reports
/// progress while an export job is preparing.
typedef struct mano_video_soundtrack_renderer mano_video_soundtrack_renderer_t;

/// Creates a renderer for `plan`, updating `progress` as blocks are written.
/// Release it with `mano_video_soundtrack_renderer_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_soundtrack_renderer_t *
mano_video_soundtrack_renderer_create(const mano_video_export_plan_t *plan,
                                      _Atomic float *progress);

/// Releases `renderer`; NULL is a no-op.
void mano_video_soundtrack_renderer_destroy(
    mano_video_soundtrack_renderer_t *renderer);

/// Opens the destination PCM file for binary streaming; false on failure.
bool mano_video_soundtrack_renderer_open(
    mano_video_soundtrack_renderer_t *renderer);

/// Mixes one timeline into the open PCM stream and fills `result`.
mano_status_t mano_video_soundtrack_renderer_mix(
    mano_video_soundtrack_renderer_t *renderer,
    const mano_video_export_timeline_t *timeline, float progress_base,
    const _Atomic bool *cancel, mano_video_audio_result_t *result);

/// Decodes voices, builds the timeline, writes the whole soundtrack to
/// `plan->pcm_path` and fills `result`; observes `cancel`.
mano_status_t
mano_video_soundtrack_renderer_render(const mano_video_export_plan_t *plan,
                                      mano_video_audio_result_t *result,
                                      const _Atomic bool *cancel);

#endif // MANO_GAME_VIDEO_SOUNDTRACK_RENDERER_H
