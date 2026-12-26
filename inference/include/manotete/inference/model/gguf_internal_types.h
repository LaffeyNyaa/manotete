#ifndef MANOTETE_INFERENCE_MODEL_GGUF_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_MODEL_GGUF_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::inference::model {
/// Block layout of one GGML type, as the container's index table records it.
struct type_entry {
    std::uint64_t block_elements;
    std::uint64_t block_bytes;
};
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_GGUF_INTERNAL_TYPES_H
