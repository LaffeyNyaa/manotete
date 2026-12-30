#ifndef MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
#define MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/translate/gpu_kernel_shapes_types.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

/// @return Workgroup count covering `count` flat elements.
uint32_t mano_gpu_groups(uint32_t count);

/// @return Device bytes one layer's key or value cache takes.
size_t mano_gpu_kv_cache_bytes(const mano_model_view_t *model);

#endif // MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
