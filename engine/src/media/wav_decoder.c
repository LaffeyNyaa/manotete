#include "manotete/engine/media/wav_decoder.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/clip.h"

// Reads one typed sample out of the decoded buffer through memcpy, so the
// byte block SDL hands back never needs an alignment or aliasing assumption.
static float sample_f32(const uint8_t *data, size_t index) {
    float value = 0.0F;
    memcpy(&value, data + (index * sizeof(float)), sizeof(float));
    return value;
}

static float sample_s16(const uint8_t *data, size_t index) {
    int16_t value = 0;
    memcpy(&value, data + (index * sizeof(int16_t)), sizeof(int16_t));
    return (float)value / 32768.0F;
}

static float sample_u8(const uint8_t *data, size_t index) {
    return ((float)data[index] - 128.0F) / 128.0F;
}

mano_status_t mano_wav_decoder_decode(const uint8_t *bytes, size_t size,
                                      mano_clip_t **out) {
    if (out == NULL || (bytes == NULL && size > 0U)) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    SDL_IOStream *io = SDL_IOFromConstMem(bytes, size);

    if (io == NULL) {
        return MANO_ERR_PARSE;
    }

    SDL_AudioSpec spec;
    uint8_t *decoded = NULL;
    uint32_t wav_size = 0U;

    const bool loaded = SDL_LoadWAV_IO(io, false, &spec, &decoded, &wav_size);

    SDL_CloseIO(io);

    if (!loaded) {
        return MANO_ERR_PARSE;
    }

    if (spec.channels <= 0 || spec.freq <= 0 || decoded == NULL) {
        SDL_free(decoded);
        return MANO_ERR_PARSE;
    }

    const size_t channel_count = (size_t)spec.channels;
    size_t sample_size = 0U;
    int kind = 0;

    if (spec.format == SDL_AUDIO_F32) {
        sample_size = sizeof(float);
        kind = 1;
    } else if (spec.format == SDL_AUDIO_S16) {
        sample_size = sizeof(int16_t);
        kind = 2;
    } else if (spec.format == SDL_AUDIO_U8) {
        sample_size = sizeof(uint8_t);
        kind = 3;
    } else {
        SDL_free(decoded);
        return MANO_ERR_PARSE;
    }

    if (channel_count > (SIZE_MAX / sample_size)) {
        SDL_free(decoded);
        return MANO_ERR_RANGE;
    }

    const size_t frame_bytes = sample_size * channel_count;
    const size_t frames = (size_t)wav_size / frame_bytes;

    if (frames == 0U) {
        SDL_free(decoded);
        return MANO_ERR_PARSE;
    }

    if (frames > (SIZE_MAX / sizeof(float))) {
        SDL_free(decoded);
        return MANO_ERR_RANGE;
    }

    mano_clip_t *clip = NULL;
    const mano_status_t created = mano_clip_create(spec.freq, &clip);

    if (created != MANO_OK) {
        SDL_free(decoded);
        return created;
    }

    const mano_status_t resized = mano_clip_resize(clip, frames);

    if (resized != MANO_OK) {
        mano_clip_destroy(clip);
        SDL_free(decoded);
        return resized;
    }

    float *samples = mano_clip_samples(clip);

    for (size_t frame = 0U; frame < frames; ++frame) {
        float value = 0.0F;
        const size_t base = frame * channel_count;

        for (size_t channel = 0U; channel < channel_count; ++channel) {
            const size_t index = base + channel;

            if (kind == 1) {
                value += sample_f32(decoded, index);
            } else if (kind == 2) {
                value += sample_s16(decoded, index);
            } else {
                value += sample_u8(decoded, index);
            }
        }

        samples[frame] = value / (float)channel_count;
    }

    SDL_free(decoded);
    *out = clip;
    return MANO_OK;
}
