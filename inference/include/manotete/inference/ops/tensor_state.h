#pragma once

#include <cstdint>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {

inline constexpr int quant_scale_size = 12;
inline constexpr int q4_k_block_bytes = 144;
inline constexpr int q6_k_block_bytes = 210;

struct q4_k_block {
    std::uint16_t d;
    std::uint16_t dmin;
    std::uint8_t scales[quant_scale_size];
    std::uint8_t qs[quant_group_size / 2];
};

struct q6_k_block {
    std::uint8_t ql[quant_group_size / 2];
    std::uint8_t qh[quant_group_size / 4];
    std::int8_t scales[quant_group_size / 16];
    std::uint16_t d;
};

static_assert(sizeof(q4_k_block) == q4_k_block_bytes, "wrong q4_K block size");
static_assert(sizeof(q6_k_block) == q6_k_block_bytes, "wrong q6_K block size");

/**
 * Unpacks the 6-bit scale and min values of Q4_K sub-block index from the
 * packed 12-byte scale array.
 */
void quant_scale_min_k4(int index, const std::uint8_t *scales,
                        std::uint8_t *scale, std::uint8_t *min);

/**
 * Dequantizes row_count consecutive rows of row_elems elements each, starting
 * at flat row index row_begin, from packed weights into dst.
 */
int weight_dequant_rows(const void *weights, weight_type type,
                        std::uint64_t row_elems, std::uint64_t row_begin,
                        std::uint64_t row_count, float *dst);

} // namespace manotete::inference::ops
