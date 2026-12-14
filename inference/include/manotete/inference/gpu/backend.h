#ifndef MANOTETE_INFERENCE_GPU_BACKEND_H
#define MANOTETE_INFERENCE_GPU_BACKEND_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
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
    const shader *shader;
    void *backend;
    bool from_cache;
};

struct binding_ref {
    std::uint32_t slot;
    buffer *buffer;
};

/** State shared by the public device wrapper and the platform backend. */
struct backend_state {
    void *platform = nullptr;
};

/** One implementation of this table is compiled per platform. */
struct backend {
    bool (*create)(backend_state *state);
    void (*destroy)(backend_state *state);
    bool (*buffer_create)(backend_state *state, buffer *record);
    void (*buffer_destroy)(backend_state *state, buffer *record);

    bool (*buffer_upload)(backend_state *state, const buffer *buffer,
                          const void *data, std::size_t bytes,
                          std::size_t offset);

    bool (*buffer_download)(backend_state *state, const buffer *buffer,
                            void *data, std::size_t bytes, std::size_t offset);

    bool (*kernel_compile)(backend_state *state, const void *code,
                           std::size_t size, void **out_kernel);

    void (*kernel_destroy)(backend_state *state, void *kernel);

    bool (*kernel_binary_export)(backend_state *state, void *kernel,
                                 void **out_data, std::size_t *out_size,
                                 std::uint32_t *out_format);

    bool (*kernel_binary_import)(backend_state *state, std::uint32_t format,
                                 const void *data, std::size_t size,
                                 void **out_kernel);

    bool (*dispatch)(backend_state *state, void *kernel, std::uint32_t gx,
                     std::uint32_t gy, std::uint32_t gz,
                     const param_block *params, const binding_ref *bindings,
                     std::size_t binding_count);

    /** True when the device or context is gone and no further work can run. */
    bool (*device_lost)(const backend_state *state);

    std::size_t (*adapter_total_bytes)(const backend_state *state);
    void (*fingerprint)(const backend_state *state, std::uint64_t *out_hash);
    bool supports_slot_alias;
};

/** Defined by the compiled backend translation unit. */
extern const backend backend_ops;

/** The bytes and seed one FNV-1a pass consumes, kept together so a swapped
    size and seed can never compile; the hashed byte sequence is unchanged. */
struct hash_input {
    const void *data;
    std::size_t size;
    std::uint64_t seed;
};

/** FNV-1a over the bytes, seeded so hashes chain. Held here because the
    backends fingerprint their adapter with it and the kernel cache keys off
    the combined result. */
std::uint64_t hash(const hash_input &input);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_BACKEND_H
