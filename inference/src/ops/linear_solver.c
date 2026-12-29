#include "manotete/inference/ops/linear_solver.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor.h"

// The solver only decides which GEMM path a call takes; the scratch comes out
// of the caller's arena so one forward pass keeps reusing one workspace.

struct mano_linear_solver {
    float *out;
    mano_arena_t *scratch;
};

mano_linear_solver_t *mano_linear_solver_create(float *out,
                                                mano_arena_t *scratch) {
    if (out == NULL || scratch == NULL) {
        return NULL;
    }

    mano_linear_solver_t *solver = malloc(sizeof(mano_linear_solver_t));

    if (solver == NULL) {
        return NULL;
    }

    solver->out = out;
    solver->scratch = scratch;
    return solver;
}

void mano_linear_solver_destroy(mano_linear_solver_t *solver) { free(solver); }

mano_status_t mano_linear_solver_linear(mano_linear_solver_t *solver,
                                        const float *x, const void *weights,
                                        mano_weight_type_t type,
                                        mano_linear_shape_t shape,
                                        mano_linear_options_t options) {
    if (solver == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!mano_gemm_args_valid(x, weights, solver->out, type, shape)) {
        return MANO_ERR_INVALID;
    }

    const bool quantized =
        (type == MANO_WEIGHT_TYPE_Q4_K || type == MANO_WEIGHT_TYPE_Q6_K) &&
        shape.in_dim % MANO_QUANT_GROUP_SIZE == 0;

    if (quantized) {
        return mano_gemm_quantized(x, weights, type, shape, solver->out,
                                   solver->scratch);
    }

    mano_linear_options_t effective;

    effective.round_input =
        options.round_input || quantized || type == MANO_WEIGHT_TYPE_F16;

    effective.round_weights = options.round_weights || quantized;

    return mano_gemm_blocked(x, weights, type, shape, solver->out,
                             solver->scratch, effective);
}

mano_status_t mano_linear_solver_linear_f16(mano_linear_solver_t *solver,
                                            const float *x, const void *weights,
                                            mano_weight_type_t type,
                                            mano_linear_shape_t shape) {
    if (solver == NULL ||
        !mano_gemm_args_valid(x, weights, solver->out, type, shape)) {
        return MANO_ERR_INVALID;
    }

    const bool quantized =
        (type == MANO_WEIGHT_TYPE_Q4_K || type == MANO_WEIGHT_TYPE_Q6_K) &&
        shape.in_dim % MANO_QUANT_GROUP_SIZE == 0;

    mano_linear_options_t options;

    // The cooperative fp16 GEMM multiplies fp16 activations, so F16 and
    // quantized weights round the input; quantized blocks also round after
    // dequantizing so both operands match that GEMM bit for bit.
    options.round_input = quantized || type == MANO_WEIGHT_TYPE_F16;
    options.round_weights = quantized;

    return mano_gemm_blocked(x, weights, type, shape, solver->out,
                             solver->scratch, options);
}

mano_status_t mano_linear_solver_linear_f32(mano_linear_solver_t *solver,
                                            const float *x, const void *weights,
                                            mano_weight_type_t type,
                                            mano_linear_shape_t shape) {
    if (solver == NULL ||
        !mano_gemm_args_valid(x, weights, solver->out, type, shape)) {
        return MANO_ERR_INVALID;
    }

    mano_linear_options_t options;

    options.round_input = false;
    options.round_weights = false;

    return mano_gemm_blocked(x, weights, type, shape, solver->out,
                             solver->scratch, options);
}
