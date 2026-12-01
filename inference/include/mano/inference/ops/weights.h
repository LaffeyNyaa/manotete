#pragma once

#include <cstddef>
#include <cstdint>

#include "mano/inference/ops/tensor.h"

namespace mano::inference::ops {

/** A packed weight tensor in its stored form. */
struct packed_weight {
    void *data;
    weight_type type;
};

/** Byte size of one row of a packed weight of row_elems elements. */
std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems);

/** Byte offset of the row_offset-th row of a packed weight. */
std::size_t weight_row_offset(weight_type type, std::uint64_t row_elems,
                              std::uint64_t row_offset);

/** Byte size of rows consecutive rows of a packed weight. */
std::size_t weight_bytes(const packed_weight &weight, std::uint64_t row_elems,
                         std::uint64_t rows);

/** Dequantizes one flat row of a weight into dst. */
void weight_row(const packed_weight &weight, std::uint64_t row_elems,
                std::uint64_t row, float *dst);

} // namespace mano::inference::ops
