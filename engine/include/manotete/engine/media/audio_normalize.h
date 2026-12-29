#ifndef MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_H
#define MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize_types.h"

/// Loudness every voice source is driven toward; aliases the music reference so
/// one constant tunes both. Higher would make quiet online sources distort.
#define MANO_VOICE_TARGET_RMS MANO_AUDIO_REFERENCE_RMS

/// Blocks quieter than this count as silence, so normalization never lifts a
/// noise floor.
#define MANO_VOICE_GATE_RMS 0.02F

/// Loudest attenuation and boost the normalizer may apply.
#define MANO_VOICE_MIN_GAIN 0.30F
#define MANO_VOICE_MAX_GAIN 16.0F

/// Level above which a normalized sample is soft-clipped, so only the slice
/// that would exceed full scale is rounded off.
#define MANO_VOICE_CLIP_KNEE 0.95F

/// Non-silent audio an utterance must deliver before its gain locks.
#define MANO_VOICE_LOCK_MEASURE_MS 50U

/// Gain bounds of the per-utterance lock.
#define MANO_VOICE_LOCK_MIN_GAIN 0.25F
#define MANO_VOICE_LOCK_MAX_GAIN 4.0F

/// A locked gain is lowered to keep the measured peak under this level.
#define MANO_VOICE_LOCK_PEAK_CEILING 0.99F

/// Time constant of the per-sample glide from the gain a chunk is already
/// sounding at to a freshly locked one.
#define MANO_VOICE_GAIN_RAMP_MS 20U

/// Creates a loudness lock holding no measurement and an applied gain of one.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_voice_loudness_lock_destroy`.
/// @return OK, ERR_INVALID for a NULL `out`, or ERR_ALLOC.
mano_status_t mano_voice_loudness_lock_create(mano_voice_loudness_lock_t **out);

/// Releases `lock`; NULL is a no-op.
void mano_voice_loudness_lock_destroy(mano_voice_loudness_lock_t *lock);

/// @return True once this utterance's gain has been locked.
bool mano_voice_loudness_lock_locked(const mano_voice_loudness_lock_t *lock);

/// @return The gain locked for this utterance.
float mano_voice_loudness_lock_gain(const mano_voice_loudness_lock_t *lock);

/// @return The gain the stream was actually scaled by last.
float mano_voice_loudness_lock_applied_gain(
    const mano_voice_loudness_lock_t *lock);

/// @return Number of samples that contributed to the current measurement.
size_t
mano_voice_loudness_lock_measured(const mano_voice_loudness_lock_t *lock);

/// Sets the gain the stream was last scaled by.
void mano_voice_loudness_lock_set_applied_gain(mano_voice_loudness_lock_t *lock,
                                               float value);

/// Measures one chunk and locks the gain once enough non-silent audio has
/// accumulated; silence carries no speech to learn from.
/// @param pcm Borrowed interleaved 16-bit samples.
/// @param count Number of samples.
/// @param params Sample rate and closing flag of the chunk.
void mano_voice_loudness_lock_accumulate_chunk(mano_voice_loudness_lock_t *lock,
                                               const int16_t *pcm, size_t count,
                                               mano_normalize_params_t params);

/// Scales one chunk with the applied gain gliding toward the locked gain.
/// @param pcm Interleaved 16-bit samples scaled in place.
/// @param count Number of samples.
/// @param params Sample rate and closing flag of the chunk.
void mano_voice_loudness_lock_ramp_and_apply(mano_voice_loudness_lock_t *lock,
                                             int16_t *pcm, size_t count,
                                             mano_normalize_params_t params);

/// @param rms RMS of a whole block on the 0..1 sample scale.
/// @return Gain toward the voice target RMS clamped to the whole-clip bounds,
/// or 1.0 for silence.
float mano_voice_loudness_gain(float rms);

/// @param samples Borrowed 16-bit mono PCM.
/// @param count Number of samples.
/// @return RMS on the 0..1 sample scale, or 0 for empty input.
float mano_voice_normalizer_pcm16_rms(const int16_t *samples, size_t count);

/// Scales `samples` in place by `gain` and soft-clips above the clip knee.
void mano_voice_normalizer_apply_gain(int16_t *samples, size_t count,
                                      float gain);

/// Normalizes a whole 16-bit voice clip in place.
/// @return The applied gain.
float mano_voice_normalizer_normalize_clip_pcm16(int16_t *samples,
                                                 size_t count);

/// Normalizes a whole float voice clip in place.
void mano_voice_normalizer_normalize_clip(float *samples, size_t count);

/// Scales `pcm` in place by the utterance's gain and returns it; `lock` keeps
/// the gain fixed for the whole utterance.
/// @return Applied gain.
float mano_voice_normalizer_normalize_chunk(mano_voice_loudness_lock_t *lock,
                                            int16_t *pcm, size_t count,
                                            uint32_t sample_rate, bool closing);

/// Measures and scales one chunk in place, ramping the applied gain from the
/// value the stream was sounding at toward a freshly locked one.
/// @param pcm Interleaved 16-bit samples scaled in place.
/// @param count Number of samples.
/// @param params Sample rate the ramp and measure span are sized at, and
/// whether the chunk ends the utterance.
void mano_voice_normalizer_apply_chunk(mano_voice_loudness_lock_t *lock,
                                       int16_t *pcm, size_t count,
                                       mano_normalize_params_t params);

#endif // MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_H
