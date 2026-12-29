#include "manotete/inference/model/weights.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/gguf_state.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/status.h"

struct mano_weight_loader {
    const mano_gguf_t *gguf;
};

mano_weight_loader_t *mano_weight_loader_create(const mano_gguf_t *gguf) {
    if (gguf == NULL) {
        return NULL;
    }

    mano_weight_loader_t *loader = calloc(1U, sizeof *loader);

    if (loader == NULL) {
        return NULL;
    }

    loader->gguf = gguf;
    return loader;
}

void mano_weight_loader_destroy(mano_weight_loader_t *loader) { free(loader); }

static mano_status_t find_tensor_at(const mano_weight_loader_t *loader,
                                    const char *name, size_t name_size,
                                    const mano_gguf_tensor_t **out_tensor) {
    size_t index = 0U;

    const mano_status_t status =
        mano_gguf_find_tensor(loader->gguf, name, name_size, &index);

    if (status != MANO_OK) {
        return status;
    }

    const mano_gguf_tensor_t *tensor = mano_gguf_tensor_at(loader->gguf, index);

    if (tensor == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    *out_tensor = tensor;
    return MANO_OK;
}

mano_status_t mano_weight_loader_load(mano_weight_loader_t *loader,
                                      const char *name, size_t name_size,
                                      mano_packed_weight_t **out) {
    if (loader == NULL || name == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_gguf_tensor_t *tensor = NULL;

    const mano_status_t status =
        find_tensor_at(loader, name, name_size, &tensor);

    if (status != MANO_OK) {
        return status;
    }

    mano_weight_type_t type = MANO_WEIGHT_TYPE_F32;

    if (mano_gguf_state_weight_type(tensor->type, &type) != MANO_OK) {
        return MANO_ERR_UNSUPPORTED;
    }

    mano_packed_weight_t *weight = mano_packed_weight_create();

    if (weight == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (tensor->byte_size > (uint64_t)SIZE_MAX) {
        mano_packed_weight_destroy(weight);
        return MANO_ERR_RANGE;
    }

    const size_t bytes = (size_t)tensor->byte_size;

    // calloc gives every byte a defined value even when the read fails early.
    unsigned char *raw = calloc(bytes == 0U ? 1U : bytes, 1U);

    if (raw == NULL) {
        mano_packed_weight_destroy(weight);
        return MANO_ERR_ALLOC;
    }

    const mano_status_t read_status =
        mano_gguf_read_tensor(loader->gguf, tensor, raw, bytes);

    if (read_status != MANO_OK) {
        free(raw);
        mano_packed_weight_destroy(weight);
        return read_status;
    }

    mano_packed_weight_reset(weight, raw, type);
    *out = weight;
    return MANO_OK;
}

mano_status_t mano_weight_loader_load_float(mano_weight_loader_t *loader,
                                            const char *name, size_t name_size,
                                            float **out, size_t *out_count) {
    if (loader == NULL || name == NULL || out == NULL || out_count == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;
    *out_count = 0U;

    const mano_gguf_tensor_t *tensor = NULL;

    const mano_status_t status =
        find_tensor_at(loader, name, name_size, &tensor);

    if (status != MANO_OK) {
        return status;
    }

    return mano_gguf_read_tensor_float(loader->gguf, tensor, out, out_count);
}
