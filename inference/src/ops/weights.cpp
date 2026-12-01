/* Byte layout and row access of packed weight tensors. */

#include "mano/inference/ops/weights.h"

#include <cstring>

#include "mano/inference/ops/quant.h"
#include "mano/inference/ops/tensor_state.h"

namespace mano::inference::ops {

std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems) {
    switch (type) {
    case weight_type::F32:
        return static_cast<std::size_t>(row_elems) * 4u;
    case weight_type::F16:
        return static_cast<std::size_t>(row_elems) * 2u;
    case weight_type::Q4K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q4_k_block_bytes;
    case weight_type::Q6K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q6_k_block_bytes;
    }

    return 0;
}

std::size_t weight_row_offset(weight_type type, std::uint64_t row_elems,
                              std::uint64_t row_offset) {
    const std::size_t bytes = weight_row_bytes(type, row_elems);
    return bytes * static_cast<std::size_t>(row_offset);
}

std::size_t weight_bytes(const packed_weight &weight, std::uint64_t row_elems,
                         std::uint64_t rows) {
    return weight_row_offset(weight.type, row_elems, rows);
}

void weight_row(const packed_weight &weight, std::uint64_t row_elems,
                std::uint64_t row, float *dst) {
    const char *base = static_cast<const char *>(weight.data);

    if (weight.type == weight_type::F32) {
        std::memcpy(dst, base + row * row_elems * 4u,
                    static_cast<std::size_t>(row_elems) * sizeof(float));

        return;
    }

    if (weight.type == weight_type::F16) {
        dequantize_f16(base + row * row_elems * 2u, row_elems, dst);
        return;
    }

    weight_dequant_rows(base, weight.type, row_elems, row, 1, dst);
}

} // namespace mano::inference::ops
