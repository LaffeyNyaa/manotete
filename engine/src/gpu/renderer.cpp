#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <stb_image_write.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/backend.h"
#include "manotete/engine/gpu/shader_cache.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::gpu {
texture_slot *state::find_texture(texture_id id) {
    const auto found = std::ranges::find(textures, id, &texture_slot::id);

    if (found == textures.end()) {
        return nullptr;
    }

    return &*found;
}

texture_slot *state::reserve_texture_slot() {
    textures.emplace_back();
    return &textures.back();
}

struct renderer::impl {
    SDL_Window *window = nullptr;
    state frame_state;
    std::unique_ptr<backend> platform_backend;
    texture_id fallback = texture_none;
    std::uintptr_t fallback_handle = 0;
};

namespace {
/** Leaves the cross-fade path off and its slot reading the transparent
   fallback: the ui shader references both samplers whether or not a batch
   blends, so even a frame that never cross-fades has to bind something where
   its second image would go. */
void clear_crossfade(backend &target, state &frame_state,
                     std::uintptr_t fallback_handle) {
    target.bind_texture(frame_state, crossfade_slot, fallback_handle);
    target.set_crossfade(frame_state, {});
}
} // namespace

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

    if (!impl_->platform_backend->create(impl_->frame_state,
                                         renderer_config.window,
                                         renderer_config.vsync)) {
        throw std::runtime_error("failed to initialize the GPU backend");
    }

    impl_->frame_state.next_texture_id = 1;

    const std::array<std::uint8_t, 4> transparent = {0, 0, 0, 0};

    impl_->fallback =
        create_texture(texture_format::Rgba8, transparent.data(), 1, 1);

    if (impl_->fallback == texture_none) {
        throw std::runtime_error("failed to create the fallback texture");
    }

    const texture_slot *entry =
        impl_->frame_state.find_texture(impl_->fallback);

    impl_->fallback_handle = entry->handle;
}

renderer::~renderer() {
    texture_destroy(impl_->fallback);

    for (const texture_slot &slot : impl_->frame_state.textures) {
        impl_->platform_backend->texture_destroy(slot.handle);
    }

    impl_->platform_backend.reset();
}

SDL_Window *renderer::window() const { return impl_->window; }

texture_id renderer::create_texture(texture_format format,
                                    const std::uint8_t *pixels,
                                    std::uint32_t width, std::uint32_t height) {
    state &frame_state = impl_->frame_state;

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

    if (frame_state.max_texture_size > 0 &&
        (std::cmp_greater(width, frame_state.max_texture_size) ||
         std::cmp_greater(height, frame_state.max_texture_size))) {
        core::log_error(i18n::key::logTextureExceedsMax, width, height,
                        frame_state.max_texture_size);

        return texture_none;
    }

    const std::uintptr_t handle = impl_->platform_backend->texture_create(
        frame_state, format, pixels, width, height);

    if (handle == 0) {
        core::log_error(i18n::key::logTextureCreateNull, width, height);
        return texture_none;
    }

    texture_slot *slot = nullptr;

    try {
        slot = frame_state.reserve_texture_slot();
    } catch (...) {
        impl_->platform_backend->texture_destroy(handle);
        throw;
    }

    const texture_id id = frame_state.next_texture_id++;
    slot->id = id;
    slot->handle = handle;
    slot->width = static_cast<int>(width);
    slot->height = static_cast<int>(height);
    slot->format = format;
    return id;
}

void renderer::update_texture(texture_format format, texture_id id,
                              const texture_rect &region,
                              const std::uint8_t *pixels) {
    texture_slot *slot = impl_->frame_state.find_texture(id);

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

    impl_->platform_backend->texture_update(
        impl_->frame_state, slot->handle, format, region.x, region.y,
        region.width, region.height, pixels);
}

texture_id renderer::texture_create_rgba8(const std::uint8_t *pixels,
                                          std::uint32_t width,
                                          std::uint32_t height) {
    return create_texture(texture_format::Rgba8, pixels, width, height);
}

texture_id renderer::texture_create_r8(const std::uint8_t *pixels,
                                       std::uint32_t width,
                                       std::uint32_t height) {
    return create_texture(texture_format::R8, pixels, width, height);
}

void renderer::texture_update_r8(texture_id id, int x, int y,
                                 std::uint32_t width, std::uint32_t height,
                                 const std::uint8_t *pixels) {
    update_texture(texture_format::R8, id,
                   {.x = x, .y = y, .width = width, .height = height}, pixels);
}

void renderer::texture_destroy(texture_id id) {
    if (id == texture_none) {
        return;
    }

    texture_slot *slot = impl_->frame_state.find_texture(id);

    if (slot == nullptr) {
        return;
    }

    impl_->platform_backend->texture_destroy(slot->handle);
    *slot = impl_->frame_state.textures.back();
    impl_->frame_state.textures.pop_back();
}

std::pair<int, int> renderer::texture_size(texture_id id) const {
    if (id == texture_none) {
        return {0, 0};
    }

    const texture_slot *slot = impl_->frame_state.find_texture(id);

    if (slot == nullptr) {
        return {0, 0};
    }

    return {slot->width, slot->height};
}

void renderer::begin_frame(int pixel_width, int pixel_height) {
    impl_->platform_backend->begin_frame(impl_->frame_state, pixel_width,
                                         pixel_height);

    clear_crossfade(*impl_->platform_backend, impl_->frame_state,
                    impl_->fallback_handle);
}

void renderer::present() {
    impl_->platform_backend->present(impl_->frame_state);
}

void renderer::draw_ui_prepare(int pixel_width, int pixel_height) {
    impl_->platform_backend->use_frame(impl_->frame_state, pixel_width,
                                       pixel_height);

    clear_crossfade(*impl_->platform_backend, impl_->frame_state,
                    impl_->fallback_handle);
}

bool renderer::capture_begin(int pixel_width, int pixel_height) {
    return impl_->platform_backend->capture_begin(impl_->frame_state,
                                                  pixel_width, pixel_height);
}

bool renderer::capture_frame_begin() {
    return impl_->platform_backend->capture_frame_begin(impl_->frame_state);
}

void renderer::capture_frame_end() {
    impl_->platform_backend->capture_frame_end(impl_->frame_state);
}

bool renderer::capture_read(std::vector<std::uint8_t> &pixels, int &width,
                            int &height) {
    return impl_->platform_backend->capture_read(impl_->frame_state, pixels,
                                                 width, height);
}

void renderer::capture_end() {
    impl_->platform_backend->capture_end(impl_->frame_state);
}

bool renderer::draw_ui_upload(const void *vertices, std::size_t vertex_bytes,
                              const void *indices, std::size_t index_bytes) {
    return impl_->platform_backend->upload_stream(
        impl_->frame_state, vertices, vertex_bytes, indices, index_bytes);
}

void renderer::draw_ui_pipeline(pipeline kind, int width, int height) {
    impl_->platform_backend->use_pipeline(impl_->frame_state, kind, width,
                                          height);
}

void renderer::draw_ui_clip(std::span<const float> clip) {
    impl_->platform_backend->set_clip(impl_->frame_state, clip);
}

void renderer::draw_ui_text_mode(bool sdf) {
    impl_->platform_backend->set_text_mode(impl_->frame_state, sdf);
}

void renderer::draw_ui_texture(texture_id id) {
    const texture_slot *entry = impl_->frame_state.find_texture(id);

    // A batch whose texture was destroyed or never resolved must not keep the
    // previous binding, which would paint it with an unrelated image; the
    // transparent fallback makes it paint nothing.
    const std::uintptr_t handle =
        entry != nullptr ? entry->handle : impl_->fallback_handle;

    impl_->platform_backend->bind_texture(impl_->frame_state, 0, handle);
}

void renderer::draw_ui_crossfade(texture_id previous,
                                 std::span<const float> params) {
    if (params.size() != crossfade_param_count) {
        clear_crossfade(*impl_->platform_backend, impl_->frame_state,
                        impl_->fallback_handle);

        return;
    }

    const texture_slot *entry = impl_->frame_state.find_texture(previous);

    const std::uintptr_t handle =
        entry != nullptr ? entry->handle : impl_->fallback_handle;

    impl_->platform_backend->bind_texture(impl_->frame_state, crossfade_slot,
                                          handle);

    impl_->platform_backend->set_crossfade(impl_->frame_state, params);
}

void renderer::draw_ui_triangles(std::size_t first_index, std::uint32_t count) {
    impl_->platform_backend->draw(impl_->frame_state, first_index, count);
}

bool renderer::shader_cache_pending() const {
    return impl_->frame_state.shader_cache_pending;
}

bool renderer::shader_cache_advance() {
    state &frame_state = impl_->frame_state;

    if (!frame_state.shader_cache_pending) {
        return false;
    }

    const std::uint32_t total =
        impl_->platform_backend->warmup_steps(frame_state);

    // The warm-up draws with the ui shader, which references both samplers.
    clear_crossfade(*impl_->platform_backend, frame_state,
                    impl_->fallback_handle);

    if (frame_state.warmup_step < total) {
        impl_->platform_backend->warmup_step(frame_state,
                                             frame_state.warmup_step);

        ++frame_state.warmup_step;
        return true;
    }

    impl_->platform_backend->cache_store(frame_state);
    frame_state.shader_cache_pending = false;
    core::log_info(i18n::key::logShaderCacheStored);
    return false;
}

shader_cache_status renderer::shader_cache_progress() const {
    return shader_cache_status{
        .step = impl_->frame_state.warmup_step,
        .total = impl_->platform_backend->warmup_steps(impl_->frame_state),
    };
}
} // namespace manotete::engine::gpu
