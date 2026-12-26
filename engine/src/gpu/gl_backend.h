#ifndef MANOTETE_ENGINE_GPU_GL_BACKEND_H
#define MANOTETE_ENGINE_GPU_GL_BACKEND_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/backend.h"

namespace manotete::engine::gpu::detail {
/// The OpenGL backend: the one ui program with its stream buffers and uniform
/// blocks, and the offscreen capture target the ui draws into.
class gl_backend final : public backend {
  public:
    gl_backend();
    ~gl_backend() override;

    gl_backend(const gl_backend &) = delete;
    gl_backend &operator=(const gl_backend &) = delete;
    gl_backend(gl_backend &&) = delete;
    gl_backend &operator=(gl_backend &&) = delete;

    backend_capabilities create(SDL_Window *window, bool vsync) override;

    std::uintptr_t texture_create(texture_format format,
                                  const std::uint8_t *pixels,
                                  std::uint32_t width,
                                  std::uint32_t height) override;

    void texture_destroy(std::uintptr_t handle) override;

    bool texture_update(std::uintptr_t handle, texture_format format,
                        const texture_rect &region,
                        const std::uint8_t *pixels) override;

    void begin_frame(pixel_size surface) override;

    void use_frame(pixel_size surface) override;

    bool capture_begin(pixel_size surface) override;

    bool capture_frame_begin() override;

    void capture_frame_end() override;

    bool capture_read(std::vector<std::uint8_t> &pixels,
                      pixel_size &surface) override;

    void capture_end() override;

    bool upload_stream(const void *vertices, std::size_t vertex_bytes,
                       const void *indices, std::size_t index_bytes) override;

    void use_pipeline(pipeline kind, pixel_size surface) override;

    void set_clip(std::span<const float> rect) override;

    void set_text_mode(bool sdf) override;

    void set_crossfade(std::span<const float> params) override;

    void bind_texture(const texture_binding &binding) override;

    void draw(std::size_t first_index, std::uint32_t count) override;

    [[nodiscard]] std::uint32_t warmup_steps() const override;

    void warmup_step(std::uint32_t step) override;

    bool cache_load() override;

    void cache_store() override;

    void present() override;

  private:
    bool create_geometry();

    bool create_uniform_blocks();

    bool compile_programs();

    void upload_fragment_uniforms();

    void draw_indexed(std::size_t first_index, std::uint32_t count) const;

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::gpu::detail

#endif // MANOTETE_ENGINE_GPU_GL_BACKEND_H
