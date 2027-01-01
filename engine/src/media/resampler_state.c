#include "manotete/engine/media/resampler_state.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/media/resampler.h"

struct mano_resampler_state {
    mano_resampler_t *resampler;
};

mano_status_t mano_resampler_state_create(mano_resample_request_t request,
                                          mano_resampler_state_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_resampler_t *resampler = NULL;

    const mano_status_t created = mano_resampler_create(
        request, MANO_RESAMPLER_QUALITY_DEFAULT, &resampler);

    if (created != MANO_OK) {
        return created;
    }

    mano_resampler_state_t *state = calloc(1U, sizeof(*state));

    if (state == NULL) {
        mano_resampler_destroy(resampler);
        return MANO_ERR_ALLOC;
    }

    state->resampler = resampler;
    *out = state;
    return MANO_OK;
}

void mano_resampler_state_destroy(mano_resampler_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_resampler_destroy(state->resampler);
    free(state);
}

mano_status_t mano_resampler_state_run(mano_resampler_state_t *state,
                                       const float *input, size_t input_samples,
                                       float *output, size_t output_samples) {
    if (state == NULL || output == NULL ||
        (input == NULL && input_samples > 0U)) {
        return MANO_ERR_INVALID;
    }

    size_t total = 0U;

    const mano_status_t converted = mano_resampler_run(
        state->resampler, input, input_samples, output, output_samples, &total);

    if (converted != MANO_OK) {
        return converted;
    }

    // Drain the filter tail with silence so an upsample never loses its end.
    while (total < output_samples) {
        size_t written = 0U;

        const mano_status_t drained =
            mano_resampler_run(state->resampler, NULL, 0U, output + total,
                               output_samples - total, &written);

        if (drained != MANO_OK) {
            return drained;
        }

        if (written == 0U) {
            break;
        }

        total += written;
    }

    return MANO_OK;
}
