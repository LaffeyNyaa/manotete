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
/** The Direct3D11 backend: the device and framebuffers, and the render state
    that draws the UI onto them. */
class d3d11_backend final : public backend {
  public:
    d3d11_backend() = default;

    ~d3d11_backend() override {
        output_.unbind_frame();
        states_.shutdown();
        output_.release_device();
    }

    d3d11_backend(const d3d11_backend &) = delete;
    d3d11_backend &operator=(const d3d11_backend &) = delete;
    d3d11_backend(d3d11_backend &&) = delete;
    d3d11_backend &operator=(d3d11_backend &&) = delete;

    bool create(state &frame_state, SDL_Window *window, bool vsync) override {
        if (!output_.create(window, vsync)) {
            return false;
        }

        if (!states_.create(output_.device(), output_.context())) {
            return false;
        }

        frame_state.max_texture_size = 16384;
        frame_state.shader_cache_pending = !output_.cache_load();
        return true;
    }

    std::uintptr_t texture_create(state &frame_state, texture_format format,
                                  const std::uint8_t *pixels,
                                  std::uint32_t width,
                                  std::uint32_t height) override {
        static_cast<void>(frame_state);
        return states_.texture_create(format, pixels, width, height);
    }

    void texture_destroy(std::uintptr_t handle) override {
        d3d11_states::texture_destroy(handle);
    }

    bool texture_update(state &frame_state, std::uintptr_t handle,
                        texture_format format, int x, int y,
                        std::uint32_t width, std::uint32_t height,
                        const std::uint8_t *pixels) override {
        static_cast<void>(frame_state);

        return states_.texture_update(
            handle, format, {.x = x, .y = y, .width = width, .height = height},
            pixels);
    }

    void begin_frame(state &frame_state, int pixel_width,
                     int pixel_height) override {
        use_frame(frame_state, pixel_width, pixel_height);
        output_.clear_frame({.width = pixel_width, .height = pixel_height});
    }

    void use_frame(state &frame_state, int pixel_width,
                   int pixel_height) override {
        static_cast<void>(frame_state);

        if (!output_.prepare_frame(pixel_width, pixel_height)) {
            return;
        }

        pixel_size target = {.width = pixel_width, .height = pixel_height};

        output_.target_size(target);

        states_.apply_frame(output_.render_target(),
                            output_.depth_stencil_view(), target.width,
                            target.height);
    }

    bool capture_begin(state &frame_state, int pixel_width,
                       int pixel_height) override {
        static_cast<void>(frame_state);
        return output_.capture_begin(pixel_width, pixel_height);
    }

    bool capture_frame_begin(state &frame_state) override {
        if (!output_.capture_frame_begin()) {
            return false;
        }

        pixel_size target;

        output_.target_size(target);
        use_frame(frame_state, target.width, target.height);
        output_.clear_frame(target);
        return true;
    }

    void capture_frame_end(state &frame_state) override {
        static_cast<void>(frame_state);
        output_.capture_frame_end();
    }

    bool capture_read(state &frame_state, std::vector<std::uint8_t> &pixels,
                      int &width, int &height) override {
        static_cast<void>(frame_state);
        return output_.capture_read(pixels, width, height);
    }

    void capture_end(state &frame_state) override {
        static_cast<void>(frame_state);
        output_.capture_end();
    }

    bool upload_stream(state &frame_state, const void *vertices,
                       std::size_t vertex_bytes, const void *indices,
                       std::size_t index_bytes) override {
        static_cast<void>(frame_state);

        return states_.upload_stream(vertices, vertex_bytes, indices,
                                     index_bytes);
    }

    void use_pipeline(state &frame_state, pipeline kind, int width,
                      int height) override {
        static_cast<void>(frame_state);
        states_.use_pipeline(kind, width, height);
    }

    void set_clip(state &frame_state, std::span<const float> rect) override {
        static_cast<void>(frame_state);
        states_.set_clip(rect);
    }

    void set_text_mode(state &frame_state, bool sdf) override {
        static_cast<void>(frame_state);
        states_.set_text_mode(sdf);
    }

    void set_crossfade(state &frame_state,
                       std::span<const float> params) override {
        static_cast<void>(frame_state);
        states_.set_crossfade(params);
    }

    void bind_texture(state &frame_state, std::uint32_t slot,
                      std::uintptr_t handle) override {
        static_cast<void>(frame_state);
        states_.bind_texture({.slot = slot, .handle = handle});
    }

    void draw(state &frame_state, std::size_t first_index,
              std::uint32_t count) override {
        states_.draw(frame_state, first_index, count);
    }

    std::uint32_t warmup_steps(state &frame_state) override {
        static_cast<void>(frame_state);
        return d3d11_states::warmup_steps();
    }

    void warmup_step(state &frame_state, std::uint32_t step) override {
        states_.warmup_step(frame_state, step);
    }

    bool cache_load(state &frame_state) override {
        static_cast<void>(frame_state);
        return output_.cache_load();
    }

    void cache_store(state &frame_state) override {
        static_cast<void>(frame_state);
        output_.cache_store();
    }

    void present(state &frame_state) override {
        static_cast<void>(frame_state);
        output_.present();
    }

  private:
    d3d11_output output_;
    d3d11_states states_;
};

std::unique_ptr<backend> create_backend() {
    return std::make_unique<d3d11_backend>();
}
} // namespace manotete::engine::gpu
