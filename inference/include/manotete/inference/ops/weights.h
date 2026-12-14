#ifndef MANOTETE_INFERENCE_OPS_WEIGHTS_H
#define MANOTETE_INFERENCE_OPS_WEIGHTS_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
/** A packed weight tensor in its stored form. */
struct packed_weight {
    void *data = nullptr;
    weight_type type = weight_type::F32;
};

std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems);

/** Packed so a row span's element count and row count cannot be swapped. */
struct weight_row_span {
    std::uint64_t row_elems;
    std::uint64_t row_offset;
};

std::size_t weight_row_offset(weight_type type, const weight_row_span &span);

std::size_t weight_bytes(const packed_weight &weight, std::uint64_t row_elems,
                         std::uint64_t rows);

/** Dequantizes one flat row of a weight into dst. */
void weight_row(const packed_weight &weight, std::uint64_t row_elems,
                std::uint64_t row, float *dst);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_WEIGHTS_H
