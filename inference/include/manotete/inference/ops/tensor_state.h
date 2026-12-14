#ifndef MANOTETE_INFERENCE_OPS_TENSOR_STATE_H
#define MANOTETE_INFERENCE_OPS_TENSOR_STATE_H

#include <array>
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
    std::array<std::uint8_t, quant_scale_size> scales;
    std::array<std::uint8_t, quant_group_size / 2> qs;
};

struct q6_k_block {
    std::array<std::uint8_t, quant_group_size / 2> ql;
    std::array<std::uint8_t, quant_group_size / 4> qh;
    std::array<std::int8_t, quant_group_size / 16> scales;
    std::uint16_t d;
};

static_assert(sizeof(q4_k_block) == q4_k_block_bytes, "wrong q4_K block size");
static_assert(sizeof(q6_k_block) == q6_k_block_bytes, "wrong q6_K block size");

/** Bundled so a Q4_K scale can never land in the min slot. */
struct k4_scale_pair {
    std::uint8_t *scale;
    std::uint8_t *min;
};

/**
 * Unpacks the 6-bit scale and min values of Q4_K sub-block index from the
 * packed 12-byte scale array.
 */
void quant_scale_min_k4(int index, const std::uint8_t *scales,
                        const k4_scale_pair &out);

/** Bundled so a dequant's first row and row count cannot be exchanged. */
struct row_window {
    std::uint64_t row_begin;
    std::uint64_t row_count;
};

/**
 * Dequantizes rows.row_count consecutive rows of row_elems elements each,
 * starting at the flat row index rows.row_begin, from packed weights into dst.
 */
int weight_dequant_rows(const void *weights, weight_type type,
                        std::uint64_t row_elems, const row_window &rows,
                        float *dst);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_STATE_H
