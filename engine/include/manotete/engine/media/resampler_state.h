#ifndef MANO_ENGINE_MEDIA_RESAMPLER_STATE_H
#define MANO_ENGINE_MEDIA_RESAMPLER_STATE_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"

/// Owns the speex resampler for one conversion, so its state is released on
/// every exit path and the feed-then-drain loop advances the same state it
/// reads. The default quality keeps its short filter cheap for a whole clip
/// while still beating the linear interpolation it replaces. The handle is
/// opaque.
typedef struct mano_resampler_state mano_resampler_state_t;

/// The three numbers one conversion is described by: its channel count and
/// the input and output sample rates; bundled because they only mean something
/// together.
typedef struct mano_resample_request {
    size_t channels;
    int rate;
    int target_rate;
} mano_resample_request_t;

/// Creates a resampler for `request`.
/// @param request Channel count and the input and output rates; all positive.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_resampler_state_destroy`.
/// @return OK, ERR_INVALID for invalid arguments, or ERR_ALLOC when speex
/// cannot allocate its state.
mano_status_t mano_resampler_state_create(mano_resample_request_t request,
                                          mano_resampler_state_t **out);

/// Destroys `state`; NULL is a no-op.
void mano_resampler_state_destroy(mano_resampler_state_t *state);

/// Converts the whole interleaved `input` into `output`, feeding the input
/// first and then draining the filter with silence, so an upsample never loses
/// its tail.
/// @param input Borrowed interleaved source frames.
/// @param input_samples Float count of `input`.
/// @param output Interleaved destination frames the conversion fills.
/// @param output_samples Float count of `output`.
/// @return OK, ERR_INVALID for NULL arguments, or ERR_ALLOC when speex fails.
mano_status_t mano_resampler_state_run(mano_resampler_state_t *state,
                                       const float *input, size_t input_samples,
                                       float *output, size_t output_samples);

#endif // MANO_ENGINE_MEDIA_RESAMPLER_STATE_H
