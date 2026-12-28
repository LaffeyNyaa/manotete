#ifndef MANOTETE_INFERENCE_OPS_LINEAR_SOLVER_H
#define MANOTETE_INFERENCE_OPS_LINEAR_SOLVER_H

#include <memory>

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_types.h"

namespace manotete::inference::ops {
/// Computes linear layers into a borrowed float output view using the caller's
/// arena for dequantized weights and activation scratch.
class linear_solver {
  public:
    linear_solver(float *out, arena &scratch);
    ~linear_solver();

    linear_solver(const linear_solver &) = delete;
    linear_solver &operator=(const linear_solver &) = delete;
    linear_solver(linear_solver &&other) noexcept;
    linear_solver &operator=(linear_solver &&other) noexcept;

    /// out = x * W^T for row major x of [seq, in_dim] and weights of [out_dim,
    /// in_dim] stored in the given packed format.
    int linear(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim);

    /// Reproduces the fp16 cooperative GEMM of the reference GPU backend.
    int linear_f16(const float *x, const void *weights, weight_type type,
                   int seq, int in_dim, int out_dim);

    /// Matches the single token GPU path: fp32 math over dequantized weights.
    int linear_f32(const float *x, const void *weights, weight_type type,
                   int seq, int in_dim, int out_dim);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_LINEAR_SOLVER_H
