#include "manotete/engine/gpu/renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <stb_image_write.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/renderer_state.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu {
struct renderer::impl {
    SDL_Window *window = nullptr;
    renderer_state state;
    std::unique_ptr<backend> platform_backend;
    texture_id fallback = texture_none;
    std::uintptr_t fallback_handle = 0;
};

renderer::renderer(const config &renderer_config)
    : impl_(std::make_unique<impl>()) {
    if (renderer_config.window == nullptr) {
        throw std::runtime_error("GPU requires a window");
    }

    impl_->window = renderer_config.window;
    impl_->platform_backend = create_backend();

    if (renderer_config.clear_shader_cache) {
        clear_shader_cache_directory();
    }

    const backend_capabilities capabilities = impl_->platform_backend->create(
        renderer_config.window, renderer_config.vsync);

    if (!capabilities.created) {
        throw std::runtime_error("failed to initialize the GPU backend");
    }

    impl_->state.apply_capabilities(capabilities);

    const std::array<std::uint8_t, 4> transparent = {0, 0, 0, 0};

    impl_->fallback = create_texture(texture_format::Rgba8, transparent.data(),
                                     {.width = 1, .height = 1});

    if (impl_->fallback == texture_none) {
        throw std::runtime_error("failed to create the fallback texture");
    }

    const texture_slot *entry = impl_->state.find_texture(impl_->fallback);

    impl_->fallback_handle = entry->handle;
}

renderer::~renderer() {
    texture_destroy(impl_->fallback);

    for (const std::uintptr_t handle : impl_->state.texture_handles()) {
        impl_->platform_backend->texture_destroy(handle);
    }

    impl_->platform_backend.reset();
}

SDL_Window *renderer::window() const { return impl_->window; }

texture_id renderer::create_texture(texture_format format,
                                    const std::uint8_t *pixels,
                                    pixel_size surface) {
    renderer_state &state = impl_->state;
    const auto width = static_cast<std::uint32_t>(surface.width);
    const auto height = static_cast<std::uint32_t>(surface.height);

    if (pixels == nullptr || width == 0 || height == 0) {
        return texture_none;
    }

    const std::uint64_t texel_size = format == texture_format::R8 ? 1U : 4U;

    const std::uint64_t byte_count = static_cast<std::uint64_t>(width) *
                                     static_cast<std::uint64_t>(height) *
                                     texel_size;

    if (byte_count > max_texture_bytes) {
        core::log_error(i18n::key::logTextureTooLarge, width, height);
        return texture_none;
    }

    if (state.max_texture_size() > 0 &&
        (std::cmp_greater(width, state.max_texture_size()) ||
         std::cmp_greater(height, state.max_texture_size()))) {
        core::log_error(i18n::key::logTextureExceedsMax, width, height,
                        state.max_texture_size());

        return texture_none;
    }

    const std::uintptr_t handle =
        impl_->platform_backend->texture_create(format, pixels, width, height);

    if (handle == 0) {
        core::log_error(i18n::key::logTextureCreateNull, width, height);
        return texture_none;
    }

    const texture_slot slot{
        .id = texture_none,
        .handle = handle,
        .width = static_cast<int>(width),
        .height = static_cast<int>(height),
        .format = format,
    };

    try {
        return state.add_texture(slot);
    } catch (...) {
        impl_->platform_backend->texture_destroy(handle);
        throw;
    }
}

void renderer::update_texture(texture_format format, texture_id id,
                              const texture_rect &region,
                              const std::uint8_t *pixels) {
    const texture_slot *slot = impl_->state.find_texture(id);

    // The backend derives the source row pitch from the format it is handed, so
    // an update in the wrong format would read past the source rows.
    const bool fits = slot != nullptr && slot->format == format &&
                      region.x >= 0 && region.y >= 0 &&
                      static_cast<std::uint64_t>(region.x) + region.width <=
                          static_cast<std::uint64_t>(slot->width) &&
                      static_cast<std::uint64_t>(region.y) + region.height <=
                          static_cast<std::uint64_t>(slot->height);

    if (pixels == nullptr || region.width == 0 || region.height == 0 || !fits) {
        core::log_error(i18n::key::logTextureUpdateFailed, region.width,
                        region.height, region.x, region.y);

        return;
    }

    impl_->platform_backend->texture_update(slot->handle, format, region,
                                            pixels);
}

texture_id renderer::texture_create_rgba8(const std::uint8_t *pixels,
                                          pixel_size surface) {
    return create_texture(texture_format::Rgba8, pixels, surface);
}

texture_id renderer::texture_create_r8(const std::uint8_t *pixels,
                                       pixel_size surface) {
    return create_texture(texture_format::R8, pixels, surface);
}

void renderer::texture_update_r8(texture_id id, const texture_rect &region,
                                 const std::uint8_t *pixels) {
    update_texture(texture_format::R8, id, region, pixels);
}

void renderer::texture_destroy(texture_id id) {
    const std::uintptr_t handle = impl_->state.remove_texture(id);

    if (handle != 0) {
        impl_->platform_backend->texture_destroy(handle);
    }
}

std::pair<int, int> renderer::texture_size(texture_id id) const {
    return impl_->state.texture_size(id);
}

void renderer::begin_frame(pixel_size surface) {
    impl_->platform_backend->begin_frame(surface);
    impl_->platform_backend->clear_crossfade(impl_->fallback_handle);
}

void renderer::present() { impl_->platform_backend->present(); }

void renderer::draw_ui_prepare(pixel_size surface) {
    impl_->platform_backend->use_frame(surface);
    impl_->platform_backend->clear_crossfade(impl_->fallback_handle);
}

bool renderer::capture_begin(pixel_size surface) {
    return impl_->platform_backend->capture_begin(surface);
}

bool renderer::capture_frame_begin() {
    return impl_->platform_backend->capture_frame_begin();
}

void renderer::capture_frame_end() {
    impl_->platform_backend->capture_frame_end();
}

bool renderer::capture_read(std::vector<std::uint8_t> &pixels,
                            pixel_size &surface) {
    return impl_->platform_backend->capture_read(pixels, surface);
}

void renderer::capture_end() { impl_->platform_backend->capture_end(); }

bool renderer::draw_ui_upload(const void *vertices, std::size_t vertex_bytes,
                              const void *indices, std::size_t index_bytes) {
    return impl_->platform_backend->upload_stream(vertices, vertex_bytes,
                                                  indices, index_bytes);
}

void renderer::draw_ui_pipeline(pipeline kind, pixel_size surface) {
    impl_->platform_backend->use_pipeline(kind, surface);
}

void renderer::draw_ui_clip(std::span<const float> clip) {
    impl_->platform_backend->set_clip(clip);
}

void renderer::draw_ui_text_mode(bool sdf) {
    impl_->platform_backend->set_text_mode(sdf);
}

void renderer::draw_ui_texture(texture_id id) {
    const texture_slot *entry = impl_->state.find_texture(id);

    // A batch whose texture was destroyed or never resolved must not keep the
    // previous binding, which would paint it with an unrelated image; the
    // transparent fallback makes it paint nothing.
    const std::uintptr_t handle =
        entry != nullptr ? entry->handle : impl_->fallback_handle;

    impl_->platform_backend->bind_texture({.slot = 0, .handle = handle});
}

void renderer::draw_ui_crossfade(texture_id previous,
                                 std::span<const float> params) {
    if (params.size() != crossfade_param_count) {
        impl_->platform_backend->clear_crossfade(impl_->fallback_handle);
        return;
    }

    const texture_slot *entry = impl_->state.find_texture(previous);

    const std::uintptr_t handle =
        entry != nullptr ? entry->handle : impl_->fallback_handle;

    impl_->platform_backend->bind_texture(
        {.slot = crossfade_slot, .handle = handle});

    impl_->platform_backend->set_crossfade(params);
}

void renderer::draw_ui_triangles(std::size_t first_index, std::uint32_t count) {
    impl_->platform_backend->draw(first_index, count);
}

bool renderer::shader_cache_pending() const {
    return impl_->state.shader_cache_pending();
}

bool renderer::shader_cache_advance() {
    if (!impl_->state.shader_cache_pending()) {
        return false;
    }

    const std::uint32_t total = impl_->platform_backend->warmup_steps();

    // The warm-up draws with the ui shader, which references both samplers.
    impl_->platform_backend->clear_crossfade(impl_->fallback_handle);

    if (impl_->state.advance_warmup(total)) {
        impl_->platform_backend->warmup_step(impl_->state.warmup_step() - 1);
        return true;
    }

    impl_->platform_backend->cache_store();
    core::log_info(i18n::key::logShaderCacheStored);
    return false;
}

shader_cache_status renderer::shader_cache_progress() const {
    return shader_cache_status{
        .step = impl_->state.warmup_step(),
        .total = impl_->platform_backend->warmup_steps(),
    };
}
} // namespace manotete::engine::gpu
