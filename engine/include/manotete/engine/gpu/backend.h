#ifndef MANOTETE_ENGINE_GPU_BACKEND_H
#define MANOTETE_ENGINE_GPU_BACKEND_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::gpu {
/// One pixel-shader texture binding: the slot it fills and the view handle it
/// carries.
struct texture_binding {
    std::uint32_t slot = 0;
    std::uintptr_t handle = 0;
};

/// Platform-specific rendering backend behind the public renderer.
struct backend {
    backend() = default;
    virtual ~backend() = default;

    backend(const backend &) = delete;
    backend &operator=(const backend &) = delete;
    backend(backend &&) = delete;
    backend &operator=(backend &&) = delete;

    virtual backend_capabilities create(SDL_Window *window, bool vsync) = 0;

    virtual std::uintptr_t texture_create(texture_format format,
                                          const std::uint8_t *pixels,
                                          std::uint32_t width,
                                          std::uint32_t height) = 0;

    virtual void texture_destroy(std::uintptr_t handle) = 0;

    /// Writes tightly packed pixels into a sub-rectangle of a texture, in the
    /// same format it was created with.
    /// @return False when the handle or region is invalid.
    virtual bool texture_update(std::uintptr_t handle, texture_format format,
                                const texture_rect &region,
                                const std::uint8_t *pixels) = 0;

    virtual void begin_frame(pixel_size surface) = 0;

    /// Applies the frame state without clearing the render target, so extra
    /// UI layers can draw on top of an already drawn frame.
    virtual void use_frame(pixel_size surface) = 0;

    /// Allocates the offscreen RGBA8 target frames bracketed by
    /// `capture_frame_begin` draw into instead of the window; drawing to the
    /// window continues unchanged.
    virtual bool capture_begin(pixel_size surface) = 0;

    /// @return False when no capture target exists.
    virtual bool capture_frame_begin() = 0;

    /// Closes the offscreen frame opened by `capture_frame_begin`; cheap and
    /// safe to call repeatedly.
    virtual void capture_frame_end() = 0;

    /// Reads the capture target back as tightly packed top-left RGBA8 rows.
    /// @throws std::bad_alloc when a container or string grows.
    virtual bool capture_read(std::vector<std::uint8_t> &pixels,
                              pixel_size &surface) = 0;

    /// Releases the capture target allocated by `capture_begin`.
    virtual void capture_end() = 0;

    /// Uploads interleaved vertex and index stream data for one frame.
    /// @return False when the stream cannot be uploaded.
    virtual bool upload_stream(const void *vertices, std::size_t vertex_bytes,
                               const void *indices,
                               std::size_t index_bytes) = 0;

    virtual void use_pipeline(pipeline kind, pixel_size surface) = 0;

    virtual void set_clip(std::span<const float> clip) = 0;

    /// Selects whether the next geometry samples distance fields as glyph
    /// coverage or textures as premultiplied images.
    virtual void set_text_mode(bool sdf) = 0;

    /// Feeds the pixel cross-fade path of the ui shader from the floats
    /// `crossfade_param_count` describes; an empty span turns the path off. The
    /// outgoing image itself reaches the shader through `bind_texture` at
    /// `crossfade_slot`.
    virtual void set_crossfade(std::span<const float> params) = 0;

    /// Leaves the cross-fade path off and its slot reading `fallback_handle`:
    /// the ui shader references both samplers whether or not a batch blends.
    /// @param fallback_handle Transparent fallback texture handle to bind.
    virtual void clear_crossfade(std::uintptr_t fallback_handle) {
        bind_texture({.slot = crossfade_slot, .handle = fallback_handle});
        set_crossfade({});
    }

    virtual void bind_texture(const texture_binding &binding) = 0;

    virtual void draw(std::size_t first_index, std::uint32_t count) = 0;

    /// Returns how many warm-up steps the backend needs before the cache is
    /// complete.
    [[nodiscard]] virtual std::uint32_t warmup_steps() const = 0;

    /// Executes one warm-up step so pipelines compile without drawing.
    virtual void warmup_step(std::uint32_t step) = 0;

    /// @return False when no usable shader cache exists.
    virtual bool cache_load() = 0;

    virtual void cache_store() = 0;

    virtual void present() = 0;
};

/// Creates the backend for the current platform (D3D11 on Windows).
std::unique_ptr<backend> create_backend();
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_BACKEND_H
