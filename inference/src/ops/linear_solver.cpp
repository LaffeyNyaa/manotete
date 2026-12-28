#include "manotete/inference/ops/linear_solver.h"

#include <cstddef>
#include <memory>
#include <span>

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_view.h"

namespace manotete::inference::ops {
struct linear_solver::impl {
    tensor_view output;
    arena *scratch;
};

linear_solver::linear_solver(float *out, arena &scratch)
    : impl_(std::make_unique<impl>(
          impl{.output = tensor_view{out, 0}, .scratch = &scratch})) {}

linear_solver::~linear_solver() = default;

linear_solver::linear_solver(linear_solver &&other) noexcept = default;

linear_solver &
linear_solver::operator=(linear_solver &&other) noexcept = default;

int linear_solver::linear(const float *x, const void *weights, weight_type type,
                          int seq, int in_dim, int out_dim) {
    float *out = impl_->output.data();
    arena &scratch = *impl_->scratch;

    const gemm_kernel::linear_shape shape{
        .seq = seq,
        .in_dim = in_dim,
        .out_dim = out_dim,
    };

    if (!gemm_kernel::args_valid(x, weights, out, type, shape)) {
        return -1;
    }

    if ((type == weight_type::Q4K || type == weight_type::Q6K) &&
        in_dim % quant_group_size == 0) {
        return gemm_kernel::quantized(
            std::span<const float>{x, static_cast<std::size_t>(seq) *
                                          static_cast<std::size_t>(in_dim)},
            weights, type, shape,
            std::span<float>{out, static_cast<std::size_t>(seq) *
                                      static_cast<std::size_t>(out_dim)},
            scratch);
    }

    return linear_f16(x, weights, type, seq, in_dim, out_dim);
}

int linear_solver::linear_f16(const float *x, const void *weights,
                              weight_type type, int seq, int in_dim,
                              int out_dim) {
    float *out = impl_->output.data();
    arena &scratch = *impl_->scratch;

    const gemm_kernel::linear_shape shape{
        .seq = seq,
        .in_dim = in_dim,
        .out_dim = out_dim,
    };

    if (!gemm_kernel::args_valid(x, weights, out, type, shape)) {
        return -1;
    }

    const bool quantized =
        (type == weight_type::Q4K || type == weight_type::Q6K) &&
        in_dim % quant_group_size == 0;

    // The cooperative fp16 GEMM multiplies fp16 activations, so F16 and
    // quantized weights round the input; quantized blocks also round after
    // dequantizing so both operands match that GEMM bit for bit.
    return gemm_kernel::blocked(
        x, weights, type, shape, out, scratch,
        gemm_kernel::linear_options{
            .round_input = quantized || type == weight_type::F16,
            .round_weights = quantized,
        });
}

int linear_solver::linear_f32(const float *x, const void *weights,
                              weight_type type, int seq, int in_dim,
                              int out_dim) {
    float *out = impl_->output.data();
    arena &scratch = *impl_->scratch;

    const gemm_kernel::linear_shape shape{
        .seq = seq,
        .in_dim = in_dim,
        .out_dim = out_dim,
    };

    if (!gemm_kernel::args_valid(x, weights, out, type, shape)) {
        return -1;
    }

    return gemm_kernel::blocked(x, weights, type, shape, out, scratch,
                                gemm_kernel::linear_options{
                                    .round_input = false,
                                    .round_weights = false,
                                });
}
} // namespace manotete::inference::ops
