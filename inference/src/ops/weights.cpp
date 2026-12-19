#include "manotete/inference/ops/weights.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
std::size_t weight_row_bytes(weight_type type, std::uint64_t row_elems) {
    switch (type) {
    case weight_type::F32:
        return static_cast<std::size_t>(row_elems) * 4U;
    case weight_type::F16:
        return static_cast<std::size_t>(row_elems) * 2U;
    case weight_type::Q4K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q4_k_block_bytes;
    case weight_type::Q6K:
        return static_cast<std::size_t>(row_elems / quant_group_size) *
               q6_k_block_bytes;
    }

    return 0;
}

std::size_t weight_row_offset(weight_type type, const weight_row_span &span) {
    const std::size_t bytes = weight_row_bytes(type, span.row_elems);
    return bytes * static_cast<std::size_t>(span.row_offset);
}

std::size_t weight_bytes(const packed_weight &weight, std::uint64_t row_elems,
                         std::uint64_t rows) {
    const weight_row_span span{.row_elems = row_elems, .row_offset = rows};
    return weight_row_offset(weight.type, span);
}

void weight_row(const packed_weight &weight, std::uint64_t row_elems,
                std::uint64_t row, float *dst) {
    const char *base = static_cast<const char *>(weight.data);

    if (weight.type == weight_type::F32) {
        std::memcpy(dst,
                    std::next(base, static_cast<std::ptrdiff_t>(
                                        row * row_elems * 4ULL)),
                    static_cast<std::size_t>(row_elems) * sizeof(float));

        return;
    }

    if (weight.type == weight_type::F16) {
        dequantize_f16(std::next(base, static_cast<std::ptrdiff_t>(
                                           row * row_elems * 2ULL)),
                       row_elems, dst);

        return;
    }

    const row_window window{.row_begin = row, .row_count = 1};

    weight_dequant_rows(base, weight.type, row_elems, window, dst);
}
} // namespace manotete::inference::ops
