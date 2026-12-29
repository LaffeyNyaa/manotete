#ifndef MANO_INFERENCE_TRANSLATE_GPU_KERNEL_DISPATCH_H
#define MANO_INFERENCE_TRANSLATE_GPU_KERNEL_DISPATCH_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_layer_executor_types.h"

/// Packs the parameter block and bindings of one token-embedding gather.
mano_status_t mano_gpu_kernel_gather(mano_device_t *device,
                                     const mano_gather_buffers_t *buffers,
                                     uint32_t rows, uint32_t n_embd,
                                     mano_weight_type_t token_type);

/// Allocates `rows * dim` floats out of the translation arena.
mano_status_t mano_gpu_kernel_alloc_rows(mano_device_t *device, uint32_t rows,
                                         uint32_t dim,
                                         mano_buffer_id_t *out_id);

/// Packs the parameter block and bindings of one RMS normalisation.
mano_status_t mano_gpu_kernel_norm(mano_device_t *device, mano_buffer_id_t x,
                                   mano_buffer_id_t weight,
                                   mano_buffer_id_t out,
                                   const mano_norm_launch_t *shape);

/// Packs the parameter block and bindings of one matrix multiplication.
mano_status_t mano_gpu_kernel_matmul(mano_device_t *device, mano_buffer_id_t x,
                                     mano_buffer_id_t weights,
                                     mano_weight_type_t type,
                                     const mano_matmul_shape_t *shape,
                                     mano_buffer_id_t result);

/// Regroups flat projections into [heads, rows, head_dim].
mano_status_t mano_gpu_kernel_split_heads(mano_device_t *device,
                                          mano_buffer_id_t src,
                                          mano_buffer_id_t dst,
                                          const mano_head_geometry_t *geometry);

/// Regroups [heads, rows, head_dim] back into flat rows.
mano_status_t mano_gpu_kernel_merge_heads(mano_device_t *device,
                                          mano_buffer_id_t src,
                                          mano_buffer_id_t dst,
                                          const mano_head_geometry_t *geometry);

/// Rotates one head group by the positions buffer.
mano_status_t mano_gpu_kernel_rope(mano_device_t *device, mano_buffer_id_t x,
                                   mano_buffer_id_t positions,
                                   const mano_head_geometry_t *geometry,
                                   float theta_scale);

/// Dispatches one of the `add` or `swiglu` elementwise kernels.
mano_status_t
mano_gpu_kernel_elementwise(mano_device_t *device, const char *name,
                            size_t name_size, mano_buffer_id_t a,
                            mano_buffer_id_t b,
                            const mano_elementwise_write_t *target);

#endif // MANO_INFERENCE_TRANSLATE_GPU_KERNEL_DISPATCH_H
