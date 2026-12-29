#include "manotete/engine/media/audio_pcm.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/resampler_state.h"

// Channels in one interleaved stereo frame.
#define MANO_AUDIO_PCM_STEREO_CHANNELS 2U

float mano_audio_pcm_gain_from_mean_square(double mean) {
    if (mean <= 0.0) {
        return 1.0F;
    }

    const double rms = sqrt(mean);

    const float gain = (float)((double)MANO_AUDIO_REFERENCE_RMS / rms);

    if (gain < MANO_VOICE_MIN_GAIN) {
        return MANO_VOICE_MIN_GAIN;
    }

    if (gain > MANO_VOICE_MAX_GAIN) {
        return MANO_VOICE_MAX_GAIN;
    }

    return gain;
}

float mano_audio_pcm_loudness_gain(const float *samples, size_t count) {
    if (samples == NULL || count == 0U) {
        return 1.0F;
    }

    double sum = 0.0;

    for (size_t index = 0U; index < count; ++index) {
        const float value = samples[index];
        sum += (double)value * (double)value;
    }

    return mano_audio_pcm_gain_from_mean_square(sum / (double)count);
}

float mano_audio_pcm_music_playback_gain(float source_gain, float volume) {
    float clamped = volume;

    if (clamped < 0.0F) {
        clamped = 0.0F;
    }

    if (clamped > 1.0F) {
        clamped = 1.0F;
    }

    return source_gain * clamped;
}

void mano_audio_pcm_downmix_stereo(const float *samples, size_t sample_count,
                                   float *out) {
    if (samples == NULL || out == NULL) {
        return;
    }

    const size_t frames = sample_count / MANO_AUDIO_PCM_STEREO_CHANNELS;

    for (size_t index = 0U; index < frames; ++index) {
        const size_t base = index * MANO_AUDIO_PCM_STEREO_CHANNELS;
        out[index] = (samples[base] + samples[base + 1U]) * 0.5F;
    }
}

void mano_audio_pcm_interleave_stereo(const float *left, const float *right,
                                      size_t frame_count, float *out) {
    if (left == NULL || right == NULL || out == NULL) {
        return;
    }

    for (size_t frame = 0U; frame < frame_count; ++frame) {
        out[frame * MANO_AUDIO_PCM_STEREO_CHANNELS] = left[frame];
        out[(frame * MANO_AUDIO_PCM_STEREO_CHANNELS) + 1U] = right[frame];
    }
}

mano_status_t
mano_audio_pcm_resample_interleaved(const float *samples, size_t sample_count,
                                    size_t channels, int rate, int target_rate,
                                    float **out_samples, size_t *out_count) {
    if (out_samples == NULL || out_count == NULL ||
        (samples == NULL && sample_count > 0U)) {
        return MANO_ERR_INVALID;
    }

    *out_samples = NULL;
    *out_count = 0U;

    if (sample_count == 0U || channels == 0U || rate <= 0 || target_rate <= 0) {
        // Nothing to convert: hand back a copy of the input, as the original
        // pass-through did.
        if (sample_count == 0U) {
            return MANO_OK;
        }

        if (sample_count > (SIZE_MAX / sizeof(float))) {
            return MANO_ERR_RANGE;
        }

        float *copy = malloc(sample_count * sizeof(float));

        if (copy == NULL) {
            return MANO_ERR_ALLOC;
        }

        for (size_t index = 0U; index < sample_count; ++index) {
            copy[index] = samples[index];
        }

        *out_samples = copy;
        *out_count = sample_count;
        return MANO_OK;
    }

    const size_t frames = sample_count / channels;

    const size_t count =
        (size_t)((double)frames * (double)target_rate / (double)rate);

    if (count == 0U) {
        return MANO_OK;
    }

    if (count > (SIZE_MAX / channels) ||
        (count * channels) > (SIZE_MAX / sizeof(float))) {
        return MANO_ERR_RANGE;
    }

    const mano_resample_request_t request = {channels, rate, target_rate};

    mano_resampler_state_t *resampler = NULL;

    const mano_status_t created =
        mano_resampler_state_create(request, &resampler);

    if (created != MANO_OK) {
        return created;
    }

    const size_t out_total = count * channels;
    float *out = calloc(out_total, sizeof(float));

    if (out == NULL) {
        mano_resampler_state_destroy(resampler);
        return MANO_ERR_ALLOC;
    }

    const mano_status_t ran = mano_resampler_state_run(
        resampler, samples, sample_count, out, out_total);

    mano_resampler_state_destroy(resampler);

    if (ran != MANO_OK) {
        free(out);
        return ran;
    }

    *out_samples = out;
    *out_count = out_total;
    return MANO_OK;
}
