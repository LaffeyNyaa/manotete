#ifndef MANOTETE_INFERENCE_GPU_GL_BACKEND_H
#define MANOTETE_INFERENCE_GPU_GL_BACKEND_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/inference/gpu/backend.h"

namespace manotete::inference::gpu::detail {
/// The OpenGL backend: the EGL display with its context and shared surface,
/// the vertex array and the uniform and storage buffers a dispatch binds. Its
/// static functions are the entries of the ops table this platform compiles,
/// and the state they work on lives behind `backend_state::platform` so the
/// table stays a plain function-pointer constant.
class gl_backend final {
  public:
    gl_backend() = delete;
    gl_backend(const gl_backend &) = delete;
    gl_backend &operator=(const gl_backend &) = delete;
    gl_backend(gl_backend &&) = delete;
    gl_backend &operator=(gl_backend &&) = delete;
    ~gl_backend() = delete;

    static bool backend_create(backend_state *state);

    static void backend_destroy(backend_state *state);

    static bool buffer_create(backend_state *state, buffer *record);

    static void buffer_destroy(backend_state *state, buffer *record);

    static bool buffer_upload(backend_state *state, const buffer *record,
                              std::span<const std::byte> data,
                              std::size_t offset);

    static bool buffer_download(backend_state *state, const buffer *record,
                                std::span<std::byte> data, std::size_t offset);

    static bool kernel_compile(backend_state *state, const void *code,
                               std::size_t size, void **out_kernel);

    static void kernel_destroy(backend_state *state, void *kernel);

    static bool kernel_binary_export(backend_state *state, void *kernel,
                                     void **out_data, std::size_t *out_size,
                                     std::uint32_t *out_format);

    static bool kernel_binary_import(backend_state *state, std::uint32_t format,
                                     const void *data, std::size_t size,
                                     void **out_kernel);

    static bool dispatch(backend_state *state, void *kernel, std::uint32_t gx,
                         std::uint32_t gy, std::uint32_t gz,
                         const param_block *params, const binding_ref *refs,
                         std::size_t count);

    static bool device_lost(const backend_state *state);

    static std::size_t adapter_total_bytes(const backend_state *state);

    static void fingerprint(const backend_state *state,
                            std::uint64_t *out_hash);

  private:
    struct impl;
};
} // namespace manotete::inference::gpu::detail

#endif // MANOTETE_INFERENCE_GPU_GL_BACKEND_H
