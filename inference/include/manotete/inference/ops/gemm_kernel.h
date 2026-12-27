#ifndef MANOTETE_INFERENCE_OPS_GEMM_KERNEL_H
#define MANOTETE_INFERENCE_OPS_GEMM_KERNEL_H

#include <cstddef>
#include <span>

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_types.h"

namespace manotete::inference::ops {
/// The row blocked and quantized GEMM kernels behind the linear fast paths;
/// every scratch buffer comes out of the caller's arena.
class gemm_kernel {
  public:
    /// Sequence, input and output extents of one linear call.
    struct linear_shape {
        int seq;
        int in_dim;
        int out_dim;
    };

    /// Rounding applied to the activations and the weights.
    struct linear_options {
        bool round_input;
        bool round_weights;
    };

    /// @param type Packed storage format of the weight buffer.
    /// @return Bytes one quantized block of the format occupies, or zero when
    /// the format is not a block format.
    [[nodiscard]] static std::size_t block_bytes(weight_type type);

    /// @param in_dim Elements per weight row.
    /// @return Weight rows one dequantized row block covers.
    [[nodiscard]] static int row_block(int in_dim);

    /// @param shape Sequence, input and output extents of the call.
    /// @return Whether the buffers and extents admit the call at all.
    [[nodiscard]] static bool args_valid(const float *x, const void *weights,
                                         const float *out, weight_type type,
                                         const linear_shape &shape);

    /// out = x * W^T for a K-quant weight, with the activations quantized to
    /// Q8_K.
    /// @param shape Sequence, input and output extents of the call.
    /// @param scratch Workspace for the quantized activations.
    /// @return 0 on success, -1 on failure.
    static int quantized(std::span<const float> x, const void *weights,
                         weight_type type, const linear_shape &shape,
                         std::span<float> out, arena &scratch);

    /// out = x * W^T a block of weight rows at a time, dequantizing each block
    /// before it is multiplied.
    /// @param shape Sequence, input and output extents of the call.
    /// @param scratch Workspace for the dequantized row block.
    /// @param options Rounding applied to the activations and the weights.
    /// @return 0 on success, -1 on failure.
    static int blocked(const float *x, const void *weights, weight_type type,
                       const linear_shape &shape, float *out, arena &scratch,
                       const linear_options &options);
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_GEMM_KERNEL_H
