#include "manotete/engine/media/resampler_state.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <speex/speex_resampler.h>

#include "manotete/engine/media/audio_pcm.h"

// Frames fed per speex call, small enough that the library's state stays cheap
// to loop over for a whole clip.
#define MANO_RESAMPLER_STATE_CHUNK_FRAMES 4096U

struct mano_resampler_state {
    size_t channels;
    SpeexResamplerState *state;
};

mano_status_t mano_resampler_state_create(mano_resample_request_t request,
                                          mano_resampler_state_t **out) {
    if (out == NULL || request.channels == 0U || request.rate <= 0 ||
        request.target_rate <= 0) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_resampler_state_t *resampler = calloc(1U, sizeof(*resampler));

    if (resampler == NULL) {
        return MANO_ERR_ALLOC;
    }

    int error = RESAMPLER_ERR_SUCCESS;

    SpeexResamplerState *state = speex_resampler_init(
        (spx_uint32_t)request.channels, (spx_uint32_t)request.rate,
        (spx_uint32_t)request.target_rate, SPEEX_RESAMPLER_QUALITY_DEFAULT,
        &error);

    if (state == NULL || error != RESAMPLER_ERR_SUCCESS) {
        if (state != NULL) {
            speex_resampler_destroy(state);
        }

        free(resampler);
        return MANO_ERR_ALLOC;
    }

    resampler->channels = request.channels;
    resampler->state = state;
    *out = resampler;
    return MANO_OK;
}

void mano_resampler_state_destroy(mano_resampler_state_t *state) {
    if (state == NULL) {
        return;
    }

    speex_resampler_destroy(state->state);
    free(state);
}

mano_status_t mano_resampler_state_run(mano_resampler_state_t *state,
                                       const float *input, size_t input_samples,
                                       float *output, size_t output_samples) {
    if (state == NULL || output == NULL ||
        (input == NULL && input_samples > 0U)) {
        return MANO_ERR_INVALID;
    }

    const size_t channels = state->channels;
    const size_t out_frames = output_samples / channels;

    size_t fed = 0U;
    size_t written = 0U;
    size_t available = input_samples / channels;

    while (written < out_frames) {
        const bool draining = available == 0U;

        const size_t request =
            draining ? MANO_RESAMPLER_STATE_CHUNK_FRAMES
                     : (available < MANO_RESAMPLER_STATE_CHUNK_FRAMES
                            ? available
                            : MANO_RESAMPLER_STATE_CHUNK_FRAMES);

        spx_uint32_t in_len = (spx_uint32_t)request;

        const size_t out_room = out_frames - written;

        spx_uint32_t out_len =
            (spx_uint32_t)(out_room < MANO_RESAMPLER_STATE_CHUNK_FRAMES
                               ? out_room
                               : MANO_RESAMPLER_STATE_CHUNK_FRAMES);

        const float *source = draining ? NULL : input + (fed * channels);

        const int result = speex_resampler_process_interleaved_float(
            state->state, source, &in_len, output + (written * channels),
            &out_len);

        if (result != RESAMPLER_ERR_SUCCESS) {
            return MANO_ERR_ALLOC;
        }

        if (!draining) {
            fed += in_len;
            available -= in_len;
        }

        written += out_len;

        if (in_len == 0U && out_len == 0U) {
            break;
        }
    }

    return MANO_OK;
}
