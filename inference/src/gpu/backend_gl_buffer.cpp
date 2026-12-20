#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>

#include "manotete/inference/gpu/backend_gl_state.h"

namespace manotete::inference::gpu {
bool gl_buffer_create(backend_state *state, buffer *record) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();

    if (!gl_ensure_current(gl)) {
        return false;
    }

    std::unique_ptr<gl_buffer> buffer;

    try {
        buffer = std::make_unique<gl_buffer>();
    } catch (const std::bad_alloc &) {
        return false;
    }

    api.gen_buffers(1, &buffer->name);
    api.bind_buffer(gl_shader_storage_buffer, buffer->name);

    api.buffer_storage(
        gl_shader_storage_buffer, static_cast<GLsizeiptr>(record->bytes),
        nullptr, gl_dynamic_storage_bit | gl_map_read_bit | gl_map_write_bit);

    api.bind_buffer(gl_shader_storage_buffer, 0);

    if (api.get_error() != gl_no_error) {
        api.delete_buffers(1, &buffer->name);
        return false;
    }

    record->backend = buffer.release();
    return true;
}

void gl_buffer_destroy(backend_state *state, buffer *record) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();
    auto *buffer = static_cast<gl_buffer *>(record->backend);

    if (buffer == nullptr) {
        return;
    }

    std::unique_ptr<gl_buffer> owned(buffer);

    if (gl_ensure_current(gl)) {
        api.delete_buffers(1, &buffer->name);
    }

    owned.reset();
    record->backend = nullptr;
}

bool gl_buffer_upload(backend_state *state, const buffer *record,
                      std::span<const std::byte> data, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();
    const auto *buffer = static_cast<const gl_buffer *>(record->backend);

    if (!gl_ensure_current(gl) || buffer == nullptr || data.empty()) {
        return false;
    }

    api.bind_buffer(gl_shader_storage_buffer, buffer->name);

    api.buffer_sub_data(gl_shader_storage_buffer, static_cast<GLintptr>(offset),
                        static_cast<GLsizeiptr>(data.size()), data.data());

    api.bind_buffer(gl_shader_storage_buffer, 0);

    return api.get_error() == gl_no_error;
}

bool gl_buffer_download(backend_state *state, const buffer *record,
                        std::span<std::byte> data, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    gl_api &api = gl_api::instance();
    const auto *buffer = static_cast<const gl_buffer *>(record->backend);

    if (!gl_ensure_current(gl) || buffer == nullptr || data.empty()) {
        return false;
    }

    const GLintptr aligned_start =
        static_cast<GLintptr>(offset) & ~static_cast<GLintptr>(63);

    const GLsizeiptr length =
        static_cast<GLsizeiptr>(offset -
                                static_cast<std::size_t>(aligned_start)) +
        static_cast<GLsizeiptr>(data.size());

    api.bind_buffer(gl_shader_storage_buffer, buffer->name);
    api.memory_barrier(gl_buffer_update_barrier_bit);

    void *mapped = api.map_buffer_range(gl_shader_storage_buffer, aligned_start,
                                        length, gl_map_read_bit);

    if (mapped == nullptr) {
        api.bind_buffer(gl_shader_storage_buffer, 0);
        return false;
    }

    std::memcpy(data.data(),
                static_cast<const unsigned char *>(mapped) +
                    (offset - static_cast<std::size_t>(aligned_start)),
                data.size());

    const GLboolean unmapped = api.unmap_buffer(gl_shader_storage_buffer);

    api.bind_buffer(gl_shader_storage_buffer, 0);

    return unmapped != 0 && api.get_error() == gl_no_error;
}
} // namespace manotete::inference::gpu
