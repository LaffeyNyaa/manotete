#include "manotete/engine/media/audio_normalize.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize_types.h"
#include "manotete/engine/media/audio_pcm.h"

// Full-scale 16-bit value the analysis divides by, so a sample sits on -1..1.
#define MANO_AUDIO_NORMALIZE_PCM_PEAK 32767.0
#define MANO_AUDIO_NORMALIZE_PCM_PEAK_F 32767.0F

struct mano_voice_loudness_lock {
    double sum_squares;
    double peak;
    size_t measured;
    float gain;
    bool locked;
    float applied_gain;
};

static float limit_voice_sample(float value) {
    const float headroom = 1.0F - MANO_VOICE_CLIP_KNEE;
    const float magnitude = fabsf(value);

    if (magnitude > MANO_VOICE_CLIP_KNEE) {
        const float sign = value < 0.0F ? -1.0F : 1.0F;
        const float excess = magnitude - MANO_VOICE_CLIP_KNEE;

        value = sign *
                (MANO_VOICE_CLIP_KNEE + (headroom * tanhf(excess / headroom)));
    }

    if (value < -1.0F) {
        return -1.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

static size_t measure_span_samples(uint32_t sample_rate,
                                   uint32_t milliseconds) {
    return ((size_t)sample_rate * milliseconds) / 1000U;
}

static double lock_measured_gain(const mano_voice_loudness_lock_t *lock) {
    const double rms = sqrt(lock->sum_squares / (double)lock->measured);
    double gain = (double)MANO_VOICE_TARGET_RMS / rms;

    if (gain < (double)MANO_VOICE_LOCK_MIN_GAIN) {
        gain = (double)MANO_VOICE_LOCK_MIN_GAIN;
    }

    if (gain > (double)MANO_VOICE_LOCK_MAX_GAIN) {
        gain = (double)MANO_VOICE_LOCK_MAX_GAIN;
    }

    if (lock->peak > 0.0 &&
        gain * lock->peak > (double)MANO_VOICE_LOCK_PEAK_CEILING) {
        gain = (double)MANO_VOICE_LOCK_PEAK_CEILING / lock->peak;
    }

    return gain;
}

mano_status_t
mano_voice_loudness_lock_create(mano_voice_loudness_lock_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_voice_loudness_lock_t *lock = calloc(1U, sizeof(*lock));

    if (lock == NULL) {
        return MANO_ERR_ALLOC;
    }

    lock->gain = 1.0F;
    lock->applied_gain = 1.0F;
    *out = lock;
    return MANO_OK;
}

void mano_voice_loudness_lock_destroy(mano_voice_loudness_lock_t *lock) {
    free(lock);
}

bool mano_voice_loudness_lock_locked(const mano_voice_loudness_lock_t *lock) {
    return lock != NULL && lock->locked;
}

float mano_voice_loudness_lock_gain(const mano_voice_loudness_lock_t *lock) {
    return lock == NULL ? 1.0F : lock->gain;
}

float mano_voice_loudness_lock_applied_gain(
    const mano_voice_loudness_lock_t *lock) {
    return lock == NULL ? 1.0F : lock->applied_gain;
}

size_t
mano_voice_loudness_lock_measured(const mano_voice_loudness_lock_t *lock) {
    return lock == NULL ? 0U : lock->measured;
}

void mano_voice_loudness_lock_set_applied_gain(mano_voice_loudness_lock_t *lock,
                                               float value) {
    if (lock != NULL) {
        lock->applied_gain = value;
    }
}

void mano_voice_loudness_lock_accumulate_chunk(mano_voice_loudness_lock_t *lock,
                                               const int16_t *pcm, size_t count,
                                               mano_normalize_params_t params) {
    if (lock == NULL || pcm == NULL || count == 0U || lock->locked) {
        return;
    }

    double chunk_sum = 0.0;
    double chunk_total = 0.0;
    double chunk_peak = 0.0;

    for (size_t index = 0U; index < count; ++index) {
        const double value = (double)pcm[index] / MANO_AUDIO_NORMALIZE_PCM_PEAK;

        chunk_sum += value * value;
        chunk_total += value;

        const double magnitude = fabs(value);

        if (magnitude > chunk_peak) {
            chunk_peak = magnitude;
        }
    }

    const double total = (double)count;
    const double mean = chunk_total / total;
    const double dc_free = chunk_sum - (total * mean * mean);
    const double dc_free_sum = dc_free > 0.0 ? dc_free : 0.0;
    const double chunk_rms = sqrt(dc_free_sum / total);

    // Silence carries no speech to learn from; counting it would pull the
    // locked gain toward the noise floor and then blare the next onset.
    if (chunk_rms <= (double)MANO_VOICE_GATE_RMS) {
        return;
    }

    lock->sum_squares += dc_free_sum;
    lock->measured += count;

    if (chunk_peak > lock->peak) {
        lock->peak = chunk_peak;
    }

    const size_t needed =
        measure_span_samples(params.sample_rate, MANO_VOICE_LOCK_MEASURE_MS);

    if (!params.closing && lock->measured < needed) {
        return;
    }

    lock->gain = (float)lock_measured_gain(lock);
    lock->locked = true;
}

void mano_voice_loudness_lock_ramp_and_apply(mano_voice_loudness_lock_t *lock,
                                             int16_t *pcm, size_t count,
                                             mano_normalize_params_t params) {
    if (lock == NULL || pcm == NULL || count == 0U) {
        return;
    }

    float target = lock->gain;
    float applied = lock->applied_gain;

    if (applied == target) {
        mano_voice_normalizer_apply_gain(pcm, count, target);
        return;
    }

    const size_t span =
        measure_span_samples(params.sample_rate, MANO_VOICE_GAIN_RAMP_MS);

    const size_t ramp = params.closing ? (span < count ? span : count) : span;

    const float step =
        ramp == 0U ? target - applied : (target - applied) / (float)ramp;

    for (size_t index = 0U; index < count; ++index) {
        applied =
            fabsf(target - applied) <= fabsf(step) ? target : applied + step;

        const float value = limit_voice_sample(
            ((float)pcm[index] / MANO_AUDIO_NORMALIZE_PCM_PEAK_F) * applied);

        pcm[index] = (int16_t)(value * MANO_AUDIO_NORMALIZE_PCM_PEAK_F);
    }

    lock->applied_gain = applied;
}

float mano_voice_loudness_gain(float rms) {
    const double mean = (double)rms * (double)rms;
    return mano_audio_pcm_gain_from_mean_square(mean);
}

float mano_voice_normalizer_pcm16_rms(const int16_t *samples, size_t count) {
    if (samples == NULL || count == 0U) {
        return 0.0F;
    }

    double sum = 0.0;

    for (size_t index = 0U; index < count; ++index) {
        const float value =
            (float)samples[index] / MANO_AUDIO_NORMALIZE_PCM_PEAK_F;

        sum += (double)value * (double)value;
    }

    return sqrtf((float)(sum / (double)count));
}

void mano_voice_normalizer_apply_gain(int16_t *samples, size_t count,
                                      float gain) {
    if (samples == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        const float value = limit_voice_sample(
            ((float)samples[index] / MANO_AUDIO_NORMALIZE_PCM_PEAK_F) * gain);

        samples[index] = (int16_t)(value * MANO_AUDIO_NORMALIZE_PCM_PEAK_F);
    }
}

float mano_voice_normalizer_normalize_clip_pcm16(int16_t *samples,
                                                 size_t count) {
    const float rms = mano_voice_normalizer_pcm16_rms(samples, count);

    if (rms <= MANO_VOICE_GATE_RMS) {
        return 1.0F;
    }

    const float gain = mano_voice_loudness_gain(rms);

    mano_voice_normalizer_apply_gain(samples, count, gain);
    return gain;
}

void mano_voice_normalizer_normalize_clip(float *samples, size_t count) {
    if (samples == NULL || count == 0U) {
        return;
    }

    double sum = 0.0;

    for (size_t index = 0U; index < count; ++index) {
        sum += (double)samples[index] * (double)samples[index];
    }

    const float rms = sqrtf((float)(sum / (double)count));

    if (rms <= MANO_VOICE_GATE_RMS) {
        return;
    }

    const float gain = mano_voice_loudness_gain(rms);

    for (size_t index = 0U; index < count; ++index) {
        samples[index] = limit_voice_sample(samples[index] * gain);
    }
}

float mano_voice_normalizer_normalize_chunk(mano_voice_loudness_lock_t *lock,
                                            int16_t *pcm, size_t count,
                                            uint32_t sample_rate,
                                            bool closing) {
    if (lock == NULL || pcm == NULL || count == 0U || sample_rate == 0U) {
        return lock == NULL ? 1.0F : lock->gain;
    }

    const mano_normalize_params_t params = {sample_rate, closing};

    mano_voice_loudness_lock_accumulate_chunk(lock, pcm, count, params);

    if (!lock->locked) {
        return lock->gain;
    }

    lock->applied_gain = lock->gain;
    mano_voice_normalizer_apply_gain(pcm, count, lock->gain);
    return lock->gain;
}

void mano_voice_normalizer_apply_chunk(mano_voice_loudness_lock_t *lock,
                                       int16_t *pcm, size_t count,
                                       mano_normalize_params_t params) {
    if (lock == NULL || pcm == NULL || count == 0U ||
        params.sample_rate == 0U) {
        return;
    }

    mano_voice_loudness_lock_accumulate_chunk(lock, pcm, count, params);

    if (!lock->locked) {
        return;
    }

    mano_voice_loudness_lock_ramp_and_apply(lock, pcm, count, params);
}
