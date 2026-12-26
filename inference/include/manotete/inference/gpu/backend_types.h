#ifndef MANOTETE_INFERENCE_GPU_BACKEND_TYPES_H
#define MANOTETE_INFERENCE_GPU_BACKEND_TYPES_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/shader.h"

namespace manotete::inference::gpu {
struct buffer {
    std::uint32_t id;
    std::size_t bytes;
    bool weight;
    bool arena;
    bool leased;
    bool alive;
    std::uint32_t owner;
    void *backend;
};

struct kernel {
    const struct shader *shader;
    void *backend;
    bool from_cache;
};

struct binding_ref {
    std::uint32_t slot;
    struct buffer *buffer;
};

/// State shared by the public device wrapper and the platform backend.
struct backend_state {
    void *platform = nullptr;
};

/// The bytes and seed one FNV-1a pass consumes, kept together so a swapped
/// size and seed can never compile; the hashed byte sequence is unchanged.
struct hash_input {
    const void *data;
    std::size_t size;
    std::uint64_t seed;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_BACKEND_TYPES_H
