#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/d3d11_output.h"
#include "manotete/engine/gpu/d3d11_states.h"

namespace manotete::engine::gpu {
/// The Direct3D11 backend: the device and framebuffers, and the render state
/// that draws the UI onto them.
struct d3d11_backend final : public backend {
    d3d11_backend() = default;

    ~d3d11_backend() override {
        output.unbind_frame();
        states.shutdown();
        output.release_device();
    }

    d3d11_backend(const d3d11_backend &) = delete;
    d3d11_backend &operator=(const d3d11_backend &) = delete;
    d3d11_backend(d3d11_backend &&) = delete;
    d3d11_backend &operator=(d3d11_backend &&) = delete;

    backend_capabilities create(SDL_Window *window, bool vsync) override {
        if (!output.create(window, vsync)) {
            return {};
        }

        if (!states.create(output.device(), output.context())) {
            return {};
        }

        return {
            .created = true,
            .max_texture_size = 16384,
            .shader_cache_pending = !output.cache_load(),
        };
    }

    std::uintptr_t texture_create(texture_format format,
                                  const std::uint8_t *pixels,
                                  std::uint32_t width,
                                  std::uint32_t height) override {
        return states.texture_create(format, pixels,
                                     {
                                         .width = static_cast<int>(width),
                                         .height = static_cast<int>(height),
                                     });
    }

    void texture_destroy(std::uintptr_t handle) override {
        d3d11_states::texture_destroy(handle);
    }

    bool texture_update(std::uintptr_t handle, texture_format format,
                        const texture_rect &region,
                        const std::uint8_t *pixels) override {
        return states.texture_update(handle, format, region, pixels);
    }

    void begin_frame(pixel_size surface) override {
        use_frame(surface);
        output.clear_frame(surface);
    }

    void use_frame(pixel_size surface) override {
        if (!output.prepare_frame(surface)) {
            return;
        }

        output.target_size(surface);

        states.apply_frame(output.render_target(), output.depth_stencil_view(),
                           surface);
    }

    bool capture_begin(pixel_size surface) override {
        return output.capture_begin(surface);
    }

    bool capture_frame_begin() override {
        if (!output.capture_frame_begin()) {
            return false;
        }

        pixel_size target;

        output.target_size(target);
        use_frame(target);
        output.clear_frame(target);
        return true;
    }

    void capture_frame_end() override { output.capture_frame_end(); }

    bool capture_read(std::vector<std::uint8_t> &pixels,
                      pixel_size &surface) override {
        return output.capture_read(pixels, surface);
    }

    void capture_end() override { output.capture_end(); }

    bool upload_stream(const void *vertices, std::size_t vertex_bytes,
                       const void *indices, std::size_t index_bytes) override {
        return states.upload_stream(vertices, vertex_bytes, indices,
                                    index_bytes);
    }

    void use_pipeline(pipeline kind, pixel_size surface) override {
        states.use_pipeline(kind, surface);
    }

    void set_clip(std::span<const float> rect) override {
        states.set_clip(rect);
    }

    void set_text_mode(bool sdf) override { states.set_text_mode(sdf); }

    void set_crossfade(std::span<const float> params) override {
        states.set_crossfade(params);
    }

    void bind_texture(const texture_binding &binding) override {
        states.bind_texture(binding);
    }

    void draw(std::size_t first_index, std::uint32_t count) override {
        states.draw(first_index, count);
    }

    [[nodiscard]] std::uint32_t warmup_steps() const override {
        return d3d11_states::warmup_steps();
    }

    void warmup_step(std::uint32_t step) override { states.warmup_step(step); }

    bool cache_load() override { return output.cache_load(); }

    void cache_store() override { output.cache_store(); }

    void present() override { output.present(); }

    d3d11_output output;
    d3d11_states states;
};

std::unique_ptr<backend> create_backend() {
    return std::make_unique<d3d11_backend>();
}
} // namespace manotete::engine::gpu
