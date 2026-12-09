#pragma once

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {

/**
 * Q4_K pays off from a thousand output channels up: one wavefront covers four
 * output rows, reads the shared activations four times less and keeps four
 * times more loads in flight, so even a partly filled device still wins.
 */
constexpr std::uint32_t matmul_tile_rows(weight_type type,
                                         std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024u ? 32u : 8u;
}

constexpr std::uint32_t matmul_wave_rows(weight_type type,
                                         std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8u;
}

constexpr std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);

    return (out_dim + rows - 1u) / rows;
}

/**
 * Sequence rows one workgroup accumulates together. A batch otherwise streams
 * the whole weight set once per row; only the wide quantized paths have the
 * registers to spare.
 */
constexpr std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                                        std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;

    return quantized && out_dim >= 1024u && rows > 1u ? 4u : 1u;
}

constexpr std::uint32_t
matmul_seq_groups(weight_type type, std::uint32_t out_dim, std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);

    return (rows + tile - 1u) / tile;
}

/**
 * out = x * W^T for row major x of [seq, in_dim] and weights of [out_dim,
 * in_dim] stored in the given packed format.
 */
int linear(const float *x, const void *weights, weight_type type, int seq,
           int in_dim, int out_dim, float *out, arena &arena);

/** Reproduces the fp16 cooperative GEMM of the reference GPU backend. */
int linear_f16(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena);

/** Matches the single token GPU path: fp32 math over dequantized weights. */
int linear_f32(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena);

} // namespace manotete::inference::ops
