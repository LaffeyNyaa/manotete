#ifndef MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H
#define MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H

#include "manotete/inference/gpu/device.h"

namespace manotete::inference::translate {
/// Resident buffers of one token-embedding gather pass.
struct gather_buffers {
    gpu::buffer_id token_embd = 0;
    gpu::buffer_id tokens = 0;
    gpu::buffer_id out = 0;
};

/// Resident buffers of the final normalisation and projection stage.
struct output_buffers {
    gpu::buffer_id norm = 0;
    gpu::buffer_id projection = 0;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_TYPES_H
