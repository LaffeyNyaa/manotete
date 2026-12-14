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

    if (!gl_ensure_current(gl)) {
        return false;
    }

    std::unique_ptr<gl_buffer> buffer;

    try {
        buffer = std::make_unique<gl_buffer>();
    } catch (const std::bad_alloc &) {
        return false;
    }

    gl_gen_buffers(1, &buffer->name);
    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);

    gl_buffer_storage(
        gl_shader_storage_buffer, static_cast<GLsizeiptr>(record->bytes),
        nullptr, gl_dynamic_storage_bit | gl_map_read_bit | gl_map_write_bit);

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    if (gl_get_error() != gl_no_error) {
        gl_delete_buffers(1, &buffer->name);
        return false;
    }

    record->backend = buffer.release();
    return true;
}

void gl_buffer_destroy(backend_state *state, buffer *record) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    auto *buffer = static_cast<gl_buffer *>(record->backend);

    if (buffer == nullptr) {
        return;
    }

    std::unique_ptr<gl_buffer> owned(buffer);

    if (gl_ensure_current(gl)) {
        gl_delete_buffers(1, &buffer->name);
    }

    owned.reset();
    record->backend = nullptr;
}

bool gl_buffer_upload(backend_state *state, const buffer *record,
                      std::span<const std::byte> data, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
    const auto *buffer = static_cast<const gl_buffer *>(record->backend);

    if (!gl_ensure_current(gl) || buffer == nullptr || data.empty()) {
        return false;
    }

    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);

    gl_buffer_sub_data(gl_shader_storage_buffer, static_cast<GLintptr>(offset),
                       static_cast<GLsizeiptr>(data.size()), data.data());

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    return gl_get_error() == gl_no_error;
}

bool gl_buffer_download(backend_state *state, const buffer *record,
                        std::span<std::byte> data, std::size_t offset) {
    auto *gl = static_cast<gpu_gl *>(state->platform);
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

    gl_bind_buffer(gl_shader_storage_buffer, buffer->name);
    gl_memory_barrier(gl_buffer_update_barrier_bit);

    void *mapped = gl_map_buffer_range(gl_shader_storage_buffer, aligned_start,
                                       length, gl_map_read_bit);

    if (mapped == nullptr) {
        gl_bind_buffer(gl_shader_storage_buffer, 0);
        return false;
    }

    std::memcpy(data.data(),
                static_cast<const unsigned char *>(mapped) +
                    (offset - static_cast<std::size_t>(aligned_start)),
                data.size());

    const GLboolean unmapped = gl_unmap_buffer(gl_shader_storage_buffer);

    gl_bind_buffer(gl_shader_storage_buffer, 0);

    return unmapped != 0 && gl_get_error() == gl_no_error;
}
} // namespace manotete::inference::gpu
