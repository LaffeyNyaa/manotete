#include "manotete/engine/media/stereo_clip.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/media/audio_pcm.h"

// Channels stored interleaved per stereo frame.
#define MANO_STEREO_CLIP_CHANNELS 2U

struct mano_stereo_clip {
    float *samples;
    size_t count;
    int sample_rate;
};

// Byte count of `count` floats; a product that would wrap is refused so the
// allocation never receives a truncated size.
static mano_status_t stereo_clip_bytes(size_t count, size_t *out) {
    if (count > (SIZE_MAX / sizeof(float))) {
        return MANO_ERR_RANGE;
    }

    *out = count * sizeof(float);
    return MANO_OK;
}

mano_status_t mano_stereo_clip_create(int sample_rate,
                                      mano_stereo_clip_t **out) {
    if (out == NULL || sample_rate < 0) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_stereo_clip_t *clip = calloc(1U, sizeof(*clip));

    if (clip == NULL) {
        return MANO_ERR_ALLOC;
    }

    clip->sample_rate = sample_rate;
    *out = clip;
    return MANO_OK;
}

mano_status_t mano_stereo_clip_create_copy(const float *samples,
                                           size_t sample_count, int sample_rate,
                                           mano_stereo_clip_t **out) {
    if (out == NULL || sample_rate < 0 ||
        (samples == NULL && sample_count > 0U)) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    size_t bytes = 0U;
    mano_status_t status = stereo_clip_bytes(sample_count, &bytes);

    if (status != MANO_OK) {
        return status;
    }

    mano_stereo_clip_t *clip = calloc(1U, sizeof(*clip));

    if (clip == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (sample_count > 0U) {
        clip->samples = malloc(bytes);

        if (clip->samples == NULL) {
            free(clip);
            return MANO_ERR_ALLOC;
        }

        for (size_t index = 0U; index < sample_count; ++index) {
            clip->samples[index] = samples[index];
        }
    }

    clip->count = sample_count;
    clip->sample_rate = sample_rate;
    *out = clip;
    return MANO_OK;
}

void mano_stereo_clip_destroy(mano_stereo_clip_t *clip) {
    if (clip == NULL) {
        return;
    }

    free(clip->samples);
    free(clip);
}

mano_status_t mano_stereo_clip_resize(mano_stereo_clip_t *clip,
                                      size_t sample_count) {
    if (clip == NULL) {
        return MANO_ERR_INVALID;
    }

    size_t bytes = 0U;
    mano_status_t status = stereo_clip_bytes(sample_count, &bytes);

    if (status != MANO_OK) {
        return status;
    }

    if (sample_count == 0U) {
        free(clip->samples);
        clip->samples = NULL;
        clip->count = 0U;
        return MANO_OK;
    }

    float *grown = realloc(clip->samples, bytes);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = clip->count; index < sample_count; ++index) {
        grown[index] = 0.0F;
    }

    clip->samples = grown;
    clip->count = sample_count;
    return MANO_OK;
}

mano_status_t mano_stereo_clip_resample_to(mano_stereo_clip_t *clip,
                                           int target_rate) {
    if (clip == NULL) {
        return MANO_ERR_INVALID;
    }

    if (target_rate <= 0 || target_rate == clip->sample_rate) {
        return MANO_OK;
    }

    if (clip->count == 0U || clip->sample_rate <= 0) {
        clip->sample_rate = target_rate;
        return MANO_OK;
    }

    float *resampled = NULL;
    size_t resampled_count = 0U;

    const mano_status_t status = mano_audio_pcm_resample_interleaved(
        clip->samples, clip->count, MANO_STEREO_CLIP_CHANNELS,
        clip->sample_rate, target_rate, &resampled, &resampled_count);

    if (status != MANO_OK) {
        return status;
    }

    free(clip->samples);
    clip->samples = resampled;
    clip->count = resampled_count;
    clip->sample_rate = target_rate;
    return MANO_OK;
}

size_t mano_stereo_clip_sample_count(const mano_stereo_clip_t *clip) {
    return clip == NULL ? 0U : clip->count;
}

size_t mano_stereo_clip_frame_count(const mano_stereo_clip_t *clip) {
    return clip == NULL ? 0U : clip->count / MANO_STEREO_CLIP_CHANNELS;
}

int mano_stereo_clip_sample_rate(const mano_stereo_clip_t *clip) {
    return clip == NULL ? 0 : clip->sample_rate;
}

float *mano_stereo_clip_samples(mano_stereo_clip_t *clip) {
    return clip == NULL ? NULL : clip->samples;
}

const float *mano_stereo_clip_const_samples(const mano_stereo_clip_t *clip) {
    return clip == NULL ? NULL : clip->samples;
}
