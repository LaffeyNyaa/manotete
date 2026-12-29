#ifndef MANO_ENGINE_MEDIA_STEREO_CLIP_H
#define MANO_ENGINE_MEDIA_STEREO_CLIP_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// A decoded stereo clip; samples are interleaved left then right. The handle
/// is opaque and owns its float block.
typedef struct mano_stereo_clip mano_stereo_clip_t;

/// Creates an empty stereo clip at `sample_rate`.
/// @param sample_rate Samples per second; zero or positive.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_stereo_clip_destroy`.
/// @return OK, ERR_INVALID for a NULL `out` or negative `sample_rate`, or
/// ERR_ALLOC.
mano_status_t mano_stereo_clip_create(int sample_rate,
                                      mano_stereo_clip_t **out);

/// Creates a stereo clip holding a copy of `samples`.
/// @param samples Interleaved left/right samples; may be NULL only when
/// `sample_count` is zero.
/// @param sample_count Number of interleaved floats to copy.
/// @param sample_rate Samples per second; zero or positive.
/// @param out Receives the new handle, set to NULL on failure.
/// @return OK, ERR_INVALID for invalid arguments, ERR_RANGE when the byte
/// count overflows, or ERR_ALLOC.
mano_status_t mano_stereo_clip_create_copy(const float *samples,
                                           size_t sample_count, int sample_rate,
                                           mano_stereo_clip_t **out);

/// Releases `clip` and its sample block; NULL is a no-op.
void mano_stereo_clip_destroy(mano_stereo_clip_t *clip);

/// Grows or shrinks the interleaved sample count; appended samples read zero.
/// @return OK, ERR_INVALID for a NULL clip, ERR_RANGE on overflow, or
/// ERR_ALLOC.
mano_status_t mano_stereo_clip_resize(mano_stereo_clip_t *clip,
                                      size_t sample_count);

/// Resamples the clip in place to `target_rate` when the target is positive
/// and differs from the current rate, updating the stored rate.
/// @return OK, ERR_INVALID for a NULL clip, ERR_RANGE on overflow, or
/// ERR_ALLOC.
mano_status_t mano_stereo_clip_resample_to(mano_stereo_clip_t *clip,
                                           int target_rate);

/// @return Number of interleaved floats, or 0 for NULL.
size_t mano_stereo_clip_sample_count(const mano_stereo_clip_t *clip);

/// @return Number of interleaved stereo frames, or 0 for NULL.
size_t mano_stereo_clip_frame_count(const mano_stereo_clip_t *clip);

/// @return Samples per second, or 0 for NULL.
int mano_stereo_clip_sample_rate(const mano_stereo_clip_t *clip);

/// @return A writable pointer to the sample block, or NULL for NULL.
float *mano_stereo_clip_samples(mano_stereo_clip_t *clip);

/// @return A borrowed read-only pointer to the sample block, or NULL for NULL.
const float *mano_stereo_clip_const_samples(const mano_stereo_clip_t *clip);

#endif // MANO_ENGINE_MEDIA_STEREO_CLIP_H
