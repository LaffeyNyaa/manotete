#ifndef MANOTETE_INFERENCE_OPS_MATMUL_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_OPS_MATMUL_INTERNAL_TYPES_H

#include <array>
#include <cstdint>
#include <span>

#include "manotete/inference/ops/quant.h"

namespace manotete::inference::ops {
/// One Q8_K activation block the quantized dot products consume.
struct q8_k_block {
    float d;
    std::array<std::int8_t, quant_group_size> qs;
    std::array<std::int16_t, quant_group_size / 16> bsums;
};

struct gemm_inputs {
    std::span<const float> x;
    std::span<const float> w;
};

struct gemm_shape {
    int seq;
    int in_dim;
    int row_count;
};

struct dot_targets {
    float *acc;
    float *acc_min;
};

struct linear_shape {
    int seq;
    int in_dim;
    int out_dim;
};

struct linear_options {
    bool round_input;
    bool round_weights;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_MATMUL_INTERNAL_TYPES_H
