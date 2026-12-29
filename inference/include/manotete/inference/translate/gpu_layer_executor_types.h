#ifndef MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H
#define MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H

#include "manotete/inference/gpu/device_types.h"

/// Resident buffers of one token-embedding gather pass.
typedef struct mano_gather_buffers {
    mano_buffer_id_t token_embd;
    mano_buffer_id_t tokens;
    mano_buffer_id_t out;
} mano_gather_buffers_t;

/// Resident buffers of the final normalisation and projection stage.
typedef struct mano_output_buffers {
    mano_buffer_id_t norm;
    mano_buffer_id_t projection;
} mano_output_buffers_t;

#endif // MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H
