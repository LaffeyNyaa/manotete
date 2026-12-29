#ifndef MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
#define MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

/// Stage outcomes: continue on the device, hand the stage to the host, or fail.
typedef enum mano_gpu_stage {
    MANO_GPU_STAGE_OK = 0,
    MANO_GPU_STAGE_FALLBACK = 1,
    MANO_GPU_STAGE_ERROR = 2
} mano_gpu_stage_t;

/// @return Workgroup count covering `count` flat elements.
uint32_t mano_gpu_groups(uint32_t count);

/// @return Device bytes one layer's key or value cache takes.
size_t mano_gpu_kv_cache_bytes(const mano_model_view_t *model);

/// Launch parameters for one normalisation kernel.
typedef struct mano_norm_launch {
    uint32_t rows;
    uint32_t dim;
    float eps;
    uint32_t src_off;
} mano_norm_launch_t;

/// Extents of one GEMM launch.
typedef struct mano_matmul_shape {
    uint32_t rows;
    uint32_t in_dim;
    uint32_t out_dim;
} mano_matmul_shape_t;

/// Extents of one attention head kernel.
typedef struct mano_head_geometry {
    uint32_t rows;
    uint32_t head_dim;
    uint32_t heads;
} mano_head_geometry_t;

/// Target and element count of one elementwise kernel.
typedef struct mano_elementwise_write {
    mano_buffer_id_t out;
    uint32_t count;
} mano_elementwise_write_t;

/// Buffers handed from the projection half to the mix half.
typedef struct mano_attention_projection {
    mano_buffer_id_t qn;
    mano_buffer_id_t kn;
    mano_buffer_id_t v;
} mano_attention_projection_t;

/// Layer index and row count of one mix launch.
typedef struct mano_mix_launch {
    uint32_t index;
    uint32_t rows;
} mano_mix_launch_t;

#endif // MANO_INFERENCE_TRANSLATE_GPU_KERNEL_SHAPES_H
