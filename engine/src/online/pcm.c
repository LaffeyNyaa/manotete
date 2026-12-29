#include "manotete/engine/online/pcm.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/status.h"

struct mano_pcm16_state {
    uint8_t pending;
    bool has_pending;
};

static mano_status_t pcm16_samples_reserve(mano_pcm16_samples_t *samples,
                                           size_t extra) {
    if (extra > SIZE_MAX - samples->count) {
        return MANO_ERR_RANGE;
    }

    const size_t needed = samples->count + extra;

    if (needed <= samples->capacity) {
        return MANO_OK;
    }

    size_t capacity = samples->capacity == 0U ? 64U : samples->capacity;

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2U) {
            capacity = needed;
            break;
        }

        capacity *= 2U;
    }

    if (capacity > SIZE_MAX / sizeof(int16_t)) {
        return MANO_ERR_RANGE;
    }

    int16_t *grown = realloc(samples->items, capacity * sizeof(int16_t));

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    samples->items = grown;
    samples->capacity = capacity;
    return MANO_OK;
}

void mano_pcm16_samples_destroy(mano_pcm16_samples_t *samples) {
    if (samples == NULL) {
        return;
    }

    free(samples->items);
    samples->items = NULL;
    samples->count = 0U;
    samples->capacity = 0U;
}

mano_pcm16_state_t *mano_pcm16_state_create(void) {
    return calloc(1U, sizeof(mano_pcm16_state_t));
}

void mano_pcm16_state_destroy(mano_pcm16_state_t *state) { free(state); }

static mano_status_t add_word(mano_pcm16_samples_t *samples, uint16_t word) {
    int16_t sample = 0;
    memcpy(&sample, &word, sizeof(sample));
    samples->items[samples->count++] = sample;
    return MANO_OK;
}

mano_status_t mano_pcm16_state_feed(mano_pcm16_state_t *state,
                                    const uint8_t *data, size_t size,
                                    mano_pcm16_samples_t *out_samples) {
    if (state == NULL || out_samples == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    out_samples->count = 0U;

    const size_t expected = (size + (state->has_pending ? 1U : 0U)) / 2U;

    const mano_status_t status = pcm16_samples_reserve(out_samples, expected);

    if (status != MANO_OK) {
        return status;
    }

    size_t offset = 0U;

    if (state->has_pending && size > 0U) {
        const uint8_t pair[2] = {state->pending, data[0]};

        add_word(out_samples, mano_bytes_get_u16_le(pair));
        state->has_pending = false;
        offset = 1U;
    }

    while (size - offset >= 2U) {
        const uint8_t pair[2] = {data[offset], data[offset + 1U]};
        add_word(out_samples, mano_bytes_get_u16_le(pair));
        offset += 2U;
    }

    if (offset < size) {
        state->pending = data[offset];
        state->has_pending = true;
    }

    return MANO_OK;
}

bool mano_pcm16_state_has_pending(const mano_pcm16_state_t *state) {
    return state != NULL && state->has_pending;
}
