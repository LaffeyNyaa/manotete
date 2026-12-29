#ifndef MANO_INFERENCE_OPS_GEMM_KERNEL_H
#define MANO_INFERENCE_OPS_GEMM_KERNEL_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/ops/linear_types.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/status.h"

// Private to the ops layer: the two GEMM fast paths behind the linear solver.
// Nothing outside `src/ops` includes this header.

/// @return Bytes one quantized block of `type` occupies, or zero when the
/// format is not a block format.
size_t mano_gemm_block_bytes(mano_weight_type_t type);

/// @param in_dim Elements per weight row.
/// @return Weight rows one dequantized row block covers.
int mano_gemm_row_block(int in_dim);

/// @return True when the buffers and extents admit the call at all.
bool mano_gemm_args_valid(const float *x, const void *weights, const float *out,
                          mano_weight_type_t type, mano_linear_shape_t shape);

/// out = x * W^T for a K-quant weight, with the activations quantized to Q8_K.
/// @param scratch Workspace for the quantized activations.
/// @return OK, or ERR_INVALID/ERR_UNSUPPORTED/ERR_ALLOC on failure.
mano_status_t mano_gemm_quantized(const float *x, const void *weights,
                                  mano_weight_type_t type,
                                  mano_linear_shape_t shape, float *out,
                                  mano_arena_t *scratch);

/// out = x * W^T a block of weight rows at a time, dequantizing each block
/// before it is multiplied.
/// @param scratch Workspace for the dequantized row block, and the rounded
/// activations when `options.round_input` is set.
/// @return OK, or ERR_INVALID/ERR_UNSUPPORTED/ERR_ALLOC on failure.
mano_status_t mano_gemm_blocked(const float *x, const void *weights,
                                mano_weight_type_t type,
                                mano_linear_shape_t shape, float *out,
                                mano_arena_t *scratch,
                                mano_linear_options_t options);

#endif // MANO_INFERENCE_OPS_GEMM_KERNEL_H
