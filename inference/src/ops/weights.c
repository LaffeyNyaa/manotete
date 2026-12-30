#include "manotete/inference/ops/weights.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

struct mano_packed_weight {
    void *data;
    mano_weight_type_t type;
};

mano_packed_weight_t *mano_packed_weight_create(void) {
    mano_packed_weight_t *weight = malloc(sizeof(mano_packed_weight_t));

    if (weight == NULL) {
        return NULL;
    }

    weight->data = NULL;
    weight->type = MANO_WEIGHT_TYPE_F32;
    return weight;
}

void mano_packed_weight_destroy(mano_packed_weight_t *weight) {
    if (weight == NULL) {
        return;
    }

    free(weight->data);
    free(weight);
}

void mano_packed_weight_reset(mano_packed_weight_t *weight, void *data,
                              mano_weight_type_t type) {
    if (weight == NULL) {
        return;
    }

    free(weight->data);
    weight->data = data;
    weight->type = type;
}

void mano_packed_weight_clear(mano_packed_weight_t *weight) {
    if (weight == NULL) {
        return;
    }

    free(weight->data);
    weight->data = NULL;
    weight->type = MANO_WEIGHT_TYPE_F32;
}

void *mano_packed_weight_data(const mano_packed_weight_t *weight) {
    return weight == NULL ? NULL : weight->data;
}

mano_weight_type_t mano_packed_weight_type(const mano_packed_weight_t *weight) {
    return weight == NULL ? MANO_WEIGHT_TYPE_F32 : weight->type;
}

uint64_t mano_packed_weight_bytes(const mano_packed_weight_t *weight,
                                  uint64_t row_elems, uint64_t rows) {
    mano_weight_row_span_t span;

    span.row_elems = row_elems;
    span.row_offset = rows;

    return (uint64_t)mano_weight_row_offset(mano_packed_weight_type(weight),
                                            span);
}

size_t mano_weight_row_bytes(mano_weight_type_t type, uint64_t row_elems) {
    switch (type) {
    case MANO_WEIGHT_TYPE_F32:
        return (size_t)row_elems * 4U;
    case MANO_WEIGHT_TYPE_F16:
        return (size_t)row_elems * 2U;
    case MANO_WEIGHT_TYPE_Q4_K:
        return (size_t)(row_elems / MANO_QUANT_GROUP_SIZE) *
               MANO_Q4_K_BLOCK_BYTES;
    case MANO_WEIGHT_TYPE_Q6_K:
        return (size_t)(row_elems / MANO_QUANT_GROUP_SIZE) *
               MANO_Q6_K_BLOCK_BYTES;
    default:
        return 0U;
    }
}

size_t mano_weight_row_offset(mano_weight_type_t type,
                              mano_weight_row_span_t span) {
    const size_t bytes = mano_weight_row_bytes(type, span.row_elems);
    return bytes * (size_t)span.row_offset;
}
