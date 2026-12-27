#include "manotete/inference/ops/matmul.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <ranges>
#include <span>

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
std::uint32_t matmul_tile_rows(weight_type type, std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024U ? 32U : 8U;
}

std::uint32_t matmul_wave_rows(weight_type type, std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8U;
}

std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);
    return (out_dim + rows - 1U) / rows;
}

std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                              std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;
    return quantized && out_dim >= 1024U && rows > 1U ? 4U : 1U;
}

std::uint32_t matmul_seq_groups(weight_type type, std::uint32_t out_dim,
                                std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);
    return (rows + tile - 1U) / tile;
}

int weight_dequant_rows(const void *weights, weight_type type,
                        std::uint64_t row_elems, const row_window &rows,
                        float *dst) {
    if (weights == nullptr || dst == nullptr || row_elems == 0 ||
        rows.row_count == 0) {
        return -1;
    }

    const std::uint64_t start = rows.row_begin * row_elems;
    const std::uint64_t end = start + (rows.row_count * row_elems);
    const auto count = static_cast<std::size_t>(end - start);

    switch (type) {
    case weight_type::F32: {
        const std::span<const float> source{
            std::next(static_cast<const float *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::memcpy(dst, source.data(), count * sizeof(float));

        return 0;
    }

    case weight_type::F16: {
        const std::span<const std::uint16_t> source{
            std::next(static_cast<const std::uint16_t *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::ranges::transform(source, dst, [](std::uint16_t value) {
            return fp16_to_fp32(value);
        });

        return 0;
    }
    case weight_type::Q4K:
    case weight_type::Q6K: {
        const std::size_t block_bytes = gemm_kernel::block_bytes(type);
        const std::uint64_t first_block = start / quant_group_size;
        const std::uint64_t last_block = (end - 1) / quant_group_size;
        const auto *const blocks = static_cast<const std::uint8_t *>(weights);
        std::array<float, quant_group_size> tmp{};

        for (std::uint64_t b = first_block; b <= last_block; ++b) {
            const auto *const cursor =
                std::next(blocks, static_cast<std::ptrdiff_t>(b * block_bytes));

            if (type == weight_type::Q4K) {
                dequantize_q4_k(cursor, quant_group_size, tmp.data());
            } else {
                dequantize_q6_k(cursor, quant_group_size, tmp.data());
            }

            const std::uint64_t block_begin = b * quant_group_size;
            const std::uint64_t block_end = block_begin + quant_group_size;
            const std::uint64_t lo = block_begin < start ? start : block_begin;
            const std::uint64_t hi = block_end < end ? block_end : end;

            std::ranges::copy(
                std::span<const float>{tmp}.subspan(
                    static_cast<std::size_t>(lo - block_begin),
                    static_cast<std::size_t>(hi - lo)),
                std::next(dst, static_cast<std::ptrdiff_t>(lo - start)));
        }

        return 0;
    }
    default:
        return -1;
    }
}

int linear(const float *x, const void *weights, weight_type type, int seq,
           int in_dim, int out_dim, float *out, arena &arena) {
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
            arena);
    }

    return linear_f16(x, weights, type, seq, in_dim, out_dim, out, arena);
}

int linear_f16(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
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
        x, weights, type, shape, out, arena,
        gemm_kernel::linear_options{
            .round_input = quantized || type == weight_type::F16,
            .round_weights = quantized,
        });
}

int linear_f32(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
    const gemm_kernel::linear_shape shape{
        .seq = seq,
        .in_dim = in_dim,
        .out_dim = out_dim,
    };

    if (!gemm_kernel::args_valid(x, weights, out, type, shape)) {
        return -1;
    }

    return gemm_kernel::blocked(x, weights, type, shape, out, arena,
                                gemm_kernel::linear_options{
                                    .round_input = false,
                                    .round_weights = false,
                                });
}
} // namespace manotete::inference::ops
