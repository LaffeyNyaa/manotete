#ifndef MANO_ENGINE_MEDIA_RESAMPLER_H
#define MANO_ENGINE_MEDIA_RESAMPLER_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// The three numbers one conversion is described by: its channel count and
/// the input and output sample rates; bundled because they only mean something
/// together.
typedef struct {
    size_t channels;
    int rate;
    int target_rate;
} mano_resample_request_t;

#define MANO_RESAMPLER_QUALITY_MIN 0
#define MANO_RESAMPLER_QUALITY_MAX 10
#define MANO_RESAMPLER_QUALITY_DEFAULT 4

/// Owns the hand-written polyphase FIR resampler for one conversion: a
/// Kaiser-windowed sinc kernel evaluated at the exact rational output
/// positions, so any rate pair resamples without a phase table. Feed it input
/// through `mano_resampler_run`, then drain the filter tail with a NULL input.
/// The handle is opaque.
typedef struct mano_resampler mano_resampler_t;

/// Creates a resampler for `request`.
/// @param request Channel count and the input and output rates; all positive.
/// @param quality Filter quality between `MANO_RESAMPLER_QUALITY_MIN` and
/// `MANO_RESAMPLER_QUALITY_MAX`; it picks the kernel half-length and Kaiser
/// beta, a higher quality meaning a longer kernel.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_resampler_destroy`.
/// @return OK, ERR_INVALID for invalid arguments, or ERR_ALLOC when the state
/// cannot be allocated.
mano_status_t mano_resampler_create(mano_resample_request_t request,
                                    int quality, mano_resampler_t **out);

/// Destroys `state`; NULL is a no-op.
void mano_resampler_destroy(mano_resampler_t *state);

/// Converts interleaved float frames. With `input`, appends the input to the
/// filter history and produces every output frame whose kernel window is fully
/// fed; with `input` NULL, drains the filter with silence instead, so an
/// upsample never loses its tail.
/// @param input Borrowed interleaved source frames, or NULL to drain.
/// @param input_samples Float count of `input`; a multiple of the channels.
/// @param output Interleaved destination frames the conversion fills.
/// @param output_samples Float count of `output`; a multiple of the channels.
/// @param out_written Receives the float count written this call; may be NULL.
/// @return OK or ERR_INVALID for NULL or unaligned arguments.
mano_status_t mano_resampler_run(mano_resampler_t *state, const float *input,
                                 size_t input_samples, float *output,
                                 size_t output_samples, size_t *out_written);

#endif // MANO_ENGINE_MEDIA_RESAMPLER_H
