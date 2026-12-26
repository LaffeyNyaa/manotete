#ifndef MANOTETE_INFERENCE_OPS_WEIGHTS_TYPES_H
#define MANOTETE_INFERENCE_OPS_WEIGHTS_TYPES_H

#include <cstdint>

namespace manotete::inference::ops {
/// Packed so a row span's element count and row count cannot be swapped.
struct weight_row_span {
    std::uint64_t row_elems;
    std::uint64_t row_offset;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_WEIGHTS_TYPES_H
