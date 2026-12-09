#pragma once

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {

/** A packed weight tensor in its stored form. */
struct packed_weight {
    void *data;
    weight_type type;
};

std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems);

std::size_t weight_row_offset(weight_type type, std::uint64_t row_elems,
                              std::uint64_t row_offset);

std::size_t weight_bytes(const packed_weight &weight, std::uint64_t row_elems,
                         std::uint64_t rows);

/** Dequantizes one flat row of a weight into dst. */
void weight_row(const packed_weight &weight, std::uint64_t row_elems,
                std::uint64_t row, float *dst);

} // namespace manotete::inference::ops
