#ifndef MANOTETE_INFERENCE_MODEL_GGUF_STATE_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_MODEL_GGUF_STATE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::inference::model {
/// The container window a tensor's data range is checked against, bundled so a
/// swapped offset and size cannot compile.
struct tensor_bounds {
    std::uint64_t data_offset;
    std::uint64_t file_size;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_STATE_INTERNAL_TYPES_H
