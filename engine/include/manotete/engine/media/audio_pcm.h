#ifndef MANO_ENGINE_MEDIA_AUDIO_PCM_H
#define MANO_ENGINE_MEDIA_AUDIO_PCM_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// @param mean Mean-square level of the signal.
/// @return Gain toward the audio reference RMS clamped to the voice bounds, or
/// 1.0 for silence.
float mano_audio_pcm_gain_from_mean_square(double mean);

/// @return Gain mapping the RMS of `samples` to the audio reference RMS,
/// clamped to the voice bounds, or 1.0 for silence or empty input.
float mano_audio_pcm_loudness_gain(const float *samples, size_t count);

/// @return `source_gain` scaled by the music volume clamped to 0..1.
float mano_audio_pcm_music_playback_gain(float source_gain, float volume);

/// Averages every left/right pair of interleaved stereo `samples` into
/// `out`, which holds `sample_count / 2` floats.
void mano_audio_pcm_downmix_stereo(const float *samples, size_t sample_count,
                                   float *out);

/// Writes `frame_count` interleaved left/right pairs into `out` from separate
/// channel planes.
void mano_audio_pcm_interleave_stereo(const float *left, const float *right,
                                      size_t frame_count, float *out);

/// Resamples interleaved float samples holding `channels` channels from `rate`
/// to `target_rate`, keeping the interleaving.
/// @param samples Borrowed interleaved samples.
/// @param sample_count Number of floats in `samples`.
/// @param channels Channel count; must be positive.
/// @param rate Source rate; must be positive.
/// @param target_rate Destination rate; must be positive.
/// @param out_samples Receives a newly allocated block of `out_count` floats,
/// or NULL when the result is empty; release it with `free`. Untouched on
/// failure.
/// @param out_count Receives the float count of `out_samples`; zero on
/// failure.
/// @return OK, ERR_INVALID for invalid arguments, ERR_ALLOC, or ERR_RANGE.
mano_status_t
mano_audio_pcm_resample_interleaved(const float *samples, size_t sample_count,
                                    size_t channels, int rate, int target_rate,
                                    float **out_samples, size_t *out_count);

#endif // MANO_ENGINE_MEDIA_AUDIO_PCM_H
