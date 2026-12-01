#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "mano/inference/gpu/device.h"
#include "mano/inference/gpu/shader.h"

namespace mano::inference::gpu {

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

    bool (*kernel_compile)(backend_state *state, const char *name,
                           const void *code, std::size_t size,
                           void **out_kernel);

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

std::uint64_t hash(const void *data, std::size_t size, std::uint64_t seed);

std::size_t shader_count();

const shader *shader_at(std::size_t index);

std::string cache_directory();

std::string cache_join(const std::string &directory, const std::string &name);

bool cache_make_directory(const std::string &path);

bool cache_read(const std::string &path, std::vector<std::uint8_t> &out_data);

bool cache_write(const std::string &path, const void *data, std::size_t size);

} // namespace mano::inference::gpu
