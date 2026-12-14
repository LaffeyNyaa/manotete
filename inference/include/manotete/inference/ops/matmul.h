#ifndef MANOTETE_INFERENCE_OPS_MATMUL_H
#define MANOTETE_INFERENCE_OPS_MATMUL_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
/**
 * Q4_K pays off from a thousand output channels up: one wavefront covers four
 * output rows, reads the shared activations four times less and keeps four
 * times more loads in flight, so even a partly filled device still wins.
 */
std::uint32_t matmul_tile_rows(weight_type type, std::uint32_t out_dim);

std::uint32_t matmul_wave_rows(weight_type type, std::uint32_t out_dim);

std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim);

/**
 * Sequence rows one workgroup accumulates together. A batch otherwise streams
 * the whole weight set once per row; only the wide quantized paths have the
 * registers to spare.
 */
std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                              std::uint32_t rows);

std::uint32_t matmul_seq_groups(weight_type type, std::uint32_t out_dim,
                                std::uint32_t rows);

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

#endif // MANOTETE_INFERENCE_OPS_MATMUL_H
