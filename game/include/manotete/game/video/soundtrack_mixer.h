#ifndef MANO_GAME_VIDEO_SOUNDTRACK_MIXER_H
#define MANO_GAME_VIDEO_SOUNDTRACK_MIXER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/voice_reverb_types.h"
#include "manotete/game/video/timeline_types.h"

typedef struct mano_voice_reverb mano_voice_reverb_t;

/// One streaming block's worth of decode cursors: which line has begun and how
/// far its voice and music have advanced. The handle is opaque and owns its
/// decoded clips.
typedef struct mano_video_soundtrack_mixer mano_video_soundtrack_mixer_t;

/// Creates a silent mixer; release it with
/// `mano_video_soundtrack_mixer_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_video_soundtrack_mixer_t *mano_video_soundtrack_mixer_create(void);

/// Releases `mixer`; NULL is a no-op.
void mano_video_soundtrack_mixer_destroy(mano_video_soundtrack_mixer_t *mixer);

/// Decodes the voice and switches the looping music track for every timeline
/// line the playhead at `frame` has reached.
/// @return OK, ERR_INVALID, ERR_ALLOC, or ERR_IO when a track cannot be
/// decoded.
mano_status_t mano_video_soundtrack_mixer_start_due_lines(
    mano_video_soundtrack_mixer_t *mixer, const mano_video_export_plan_t *plan,
    const mano_video_export_timeline_t *timeline, size_t frames_per_video_frame,
    size_t frame);

/// Adds the current voice's interpolated sample to the frame's levels.
void mano_video_soundtrack_mixer_mix_voice(mano_video_soundtrack_mixer_t *mixer,
                                           const mano_voice_gains_t *gains,
                                           const mano_voice_reverb_t *reverb,
                                           const mano_stereo_frame_t *levels);

/// Adds the looping music track's frame to the levels.
void mano_video_soundtrack_mixer_mix_music(mano_video_soundtrack_mixer_t *mixer,
                                           const mano_stereo_frame_t *levels);

/// @return Samples mixed so far, one per output frame.
size_t
mano_video_soundtrack_mixer_sample(const mano_video_soundtrack_mixer_t *mixer);

/// Counts the block just mixed.
void mano_video_soundtrack_mixer_advance(mano_video_soundtrack_mixer_t *mixer,
                                         size_t frames);

#endif // MANO_GAME_VIDEO_SOUNDTRACK_MIXER_H
