#ifndef MANO_INFERENCE_OPS_LINEAR_SOLVER_H
#define MANO_INFERENCE_OPS_LINEAR_SOLVER_H

#include "manotete/inference/ops/linear_types.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/status.h"

/// Computes linear layers into a caller owned float destination, taking the
/// dequantized weight blocks and the activation scratch out of the caller's
/// arena so a forward pass reuses one workspace instead of allocating per call.
typedef struct mano_linear_solver mano_linear_solver_t;

/// @param out Borrowed destination of `seq * out_dim` floats.
/// @param scratch Arena the solver draws its workspace from.
/// @return The solver, or NULL when it cannot be allocated.
mano_linear_solver_t *mano_linear_solver_create(float *out,
                                                mano_arena_t *scratch);

/// Releases the solver; the destination and the arena stay with their owners.
/// NULL is a no-op.
void mano_linear_solver_destroy(mano_linear_solver_t *solver);

/// The general path: out = x * W^T, choosing the quantized kernel when the
/// weights are K-quant and the block divides the input, and the blocked kernel
/// otherwise. The blocked kernel rounds the activations for an F16 or K-quant
/// weight and the weights for a K-quant weight, which is the rounding the
/// reference fp16 GEMM needs; a `true` flag in `options` additionally enables
/// that rounding, never disables the reference's own.
/// @param x Row major activations of [shape->seq, shape->in_dim] floats.
/// @param weights Stored weights of [shape->out_dim, shape->in_dim].
/// @param type Storage format of `weights`.
/// @param shape Sequence, input and output extents.
/// @param options Extra rounding applied to the activations and the weights.
/// @return OK, ERR_INVALID for a NULL argument or a non-positive extent,
/// ERR_UNSUPPORTED for a format this build cannot decode, or ERR_ALLOC when
/// the scratch does not fit.
mano_status_t mano_linear_solver_linear(mano_linear_solver_t *solver,
                                        const float *x, const void *weights,
                                        mano_weight_type_t type,
                                        mano_linear_shape_t shape,
                                        mano_linear_options_t options);

/// The blocked kernel with the rounding the reference fp16 cooperative GEMM
/// uses, regardless of the type: the activations are rounded for an F16 or
/// K-quant weight and the weights are rounded for a K-quant weight.
/// out = x * W^T.
/// @return OK, ERR_INVALID for a NULL argument or a non-positive extent,
/// ERR_UNSUPPORTED for a format this build cannot decode, or ERR_ALLOC when
/// the scratch does not fit.
mano_status_t mano_linear_solver_linear_f16(mano_linear_solver_t *solver,
                                            const float *x, const void *weights,
                                            mano_weight_type_t type,
                                            mano_linear_shape_t shape);

/// The blocked kernel with no rounding at all, the fp32 math over dequantized
/// weights of the single token reference path. out = x * W^T.
/// @return OK, ERR_INVALID for a NULL argument or a non-positive extent,
/// ERR_UNSUPPORTED for a format this build cannot decode, or ERR_ALLOC when
/// the scratch does not fit.
mano_status_t mano_linear_solver_linear_f32(mano_linear_solver_t *solver,
                                            const float *x, const void *weights,
                                            mano_weight_type_t type,
                                            mano_linear_shape_t shape);

#endif // MANO_INFERENCE_OPS_LINEAR_SOLVER_H
