#include "manotete/engine/gpu/d3d11_backend.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/d3d11_output.h"
#include "manotete/engine/gpu/d3d11_states.h"

namespace manotete::engine::gpu::detail {
struct d3d11_backend::impl {
    d3d11_output output;
    d3d11_states states;
};

d3d11_backend::d3d11_backend() : impl_(std::make_unique<impl>()) {}

d3d11_backend::~d3d11_backend() {
    impl_->output.unbind_frame();
    impl_->states.shutdown();
    impl_->output.release_device();
}

backend_capabilities d3d11_backend::create(SDL_Window *window, bool vsync) {
    if (!impl_->output.create(window, vsync)) {
        return {};
    }

    if (!impl_->states.create(impl_->output.device(),
                              impl_->output.context())) {
        return {};
    }

    return {
        .created = true,
        .max_texture_size = 16384,
        .shader_cache_pending = !impl_->output.cache_load(),
    };
}

std::uintptr_t d3d11_backend::texture_create(texture_format format,
                                             const std::uint8_t *pixels,
                                             std::uint32_t width,
                                             std::uint32_t height) {
    return impl_->states.texture_create(format, pixels,
                                        {
                                            .width = static_cast<int>(width),
                                            .height = static_cast<int>(height),
                                        });
}

void d3d11_backend::texture_destroy(std::uintptr_t handle) {
    d3d11_states::texture_destroy(handle);
}

bool d3d11_backend::texture_update(std::uintptr_t handle, texture_format format,
                                   const texture_rect &region,
                                   const std::uint8_t *pixels) {
    return impl_->states.texture_update(handle, format, region, pixels);
}

void d3d11_backend::begin_frame(pixel_size surface) {
    use_frame(surface);
    impl_->output.clear_frame(surface);
}

void d3d11_backend::use_frame(pixel_size surface) {
    if (!impl_->output.prepare_frame(surface)) {
        return;
    }

    impl_->output.target_size(surface);

    impl_->states.apply_frame(impl_->output.render_target(),
                              impl_->output.depth_stencil_view(), surface);
}

bool d3d11_backend::capture_begin(pixel_size surface) {
    return impl_->output.capture_begin(surface);
}

bool d3d11_backend::capture_frame_begin() {
    if (!impl_->output.capture_frame_begin()) {
        return false;
    }

    pixel_size target;

    impl_->output.target_size(target);
    use_frame(target);
    impl_->output.clear_frame(target);
    return true;
}

void d3d11_backend::capture_frame_end() { impl_->output.capture_frame_end(); }

bool d3d11_backend::capture_read(std::vector<std::uint8_t> &pixels,
                                 pixel_size &surface) {
    return impl_->output.capture_read(pixels, surface);
}

void d3d11_backend::capture_end() { impl_->output.capture_end(); }

bool d3d11_backend::upload_stream(const void *vertices,
                                  std::size_t vertex_bytes, const void *indices,
                                  std::size_t index_bytes) {
    return impl_->states.upload_stream(vertices, vertex_bytes, indices,
                                       index_bytes);
}

void d3d11_backend::use_pipeline(pipeline kind, pixel_size surface) {
    impl_->states.use_pipeline(kind, surface);
}

void d3d11_backend::set_clip(std::span<const float> rect) {
    impl_->states.set_clip(rect);
}

void d3d11_backend::set_text_mode(bool sdf) {
    impl_->states.set_text_mode(sdf);
}

void d3d11_backend::set_crossfade(std::span<const float> params) {
    impl_->states.set_crossfade(params);
}

void d3d11_backend::bind_texture(const texture_binding &binding) {
    impl_->states.bind_texture(binding);
}

void d3d11_backend::draw(std::size_t first_index, std::uint32_t count) {
    impl_->states.draw(first_index, count);
}

std::uint32_t d3d11_backend::warmup_steps() const {
    return d3d11_states::warmup_steps();
}

void d3d11_backend::warmup_step(std::uint32_t step) {
    impl_->states.warmup_step(step);
}

bool d3d11_backend::cache_load() { return impl_->output.cache_load(); }

void d3d11_backend::cache_store() { impl_->output.cache_store(); }

void d3d11_backend::present() { impl_->output.present(); }
} // namespace manotete::engine::gpu::detail
