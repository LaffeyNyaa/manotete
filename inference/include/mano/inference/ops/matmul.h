#pragma once

#include <cstddef>
#include <cstdint>

#include "mano/inference/ops/tensor.h"

namespace mano::inference::ops {

/**
 * Output channels one matmul shader workgroup covers in one of its lanes.
 * Q4_K can let one wavefront cover four output rows, which pays off from a
 * thousand output channels up: it reads the shared activations four times less
 * and keeps four times more loads in flight, and even a layer that only fills
 * a fraction of the device is still faster that way.
 */
constexpr std::uint32_t matmul_tile_rows(weight_type type,
                                         std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024u ? 32u : 8u;
}

/** Output rows the matmul shader lets one wavefront cover. */
constexpr std::uint32_t matmul_wave_rows(weight_type type,
                                         std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8u;
}

/** Dispatch grid along x of the matmul shader. */
constexpr std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);

    return (out_dim + rows - 1u) / rows;
}

/**
 * Sequence rows one matmul workgroup accumulates together. A batch otherwise
 * streams the whole weight set once per row, so folding rows into the workgroup
 * cuts that traffic; only the wide quantized paths have the registers to spare.
 */
constexpr std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                                        std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;

    return quantized && out_dim >= 1024u && rows > 1u ? 4u : 1u;
}

/** Dispatch grid along y of the matmul shader. */
constexpr std::uint32_t
matmul_seq_groups(weight_type type, std::uint32_t out_dim, std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);

    return (rows + tile - 1u) / tile;
}

/**
 * Computes out = x * W^T for row major x of shape [seq, in_dim] and weights of
 * shape [out_dim, in_dim] stored in the given packed format.
 */
int linear(const float *x, const void *weights, weight_type type, int seq,
           int in_dim, int out_dim, float *out, arena &arena);

/**
 * Same as linear, but reproduces the fp16 cooperative GEMM of the reference
 * GPU backend for quantized weights.
 */
int linear_f16(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena);

/**
 * Same as linear, but computes in fp32 with fully dequantized weights and
 * unquantized activations, matching the single token GPU path.
 */
int linear_f32(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena);

} // namespace mano::inference::ops
