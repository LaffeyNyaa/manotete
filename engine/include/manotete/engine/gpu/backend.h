#ifndef MANOTETE_ENGINE_GPU_BACKEND_H
#define MANOTETE_ENGINE_GPU_BACKEND_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::gpu {
struct texture_slot {
    texture_id id = texture_none;
    std::uintptr_t handle = 0;
    int width = 0;
    int height = 0;
    texture_format format = texture_format::Rgba8;
};

/** State shared by the public renderer wrapper and the platform backend. */
struct state {
    int max_texture_size = 0;
    std::vector<texture_slot> textures;
    texture_id next_texture_id = 1;
    bool shader_cache_pending = false;
    std::uint32_t warmup_step = 0;

    texture_slot *find_texture(texture_id id);
    texture_slot *reserve_texture_slot();
};

/** Platform-specific rendering backend behind the public renderer. */
class backend {
  public:
    backend() = default;
    virtual ~backend() = default;

    backend(const backend &) = delete;
    backend &operator=(const backend &) = delete;
    backend(backend &&) = delete;
    backend &operator=(backend &&) = delete;

    virtual bool create(state &frame_state, SDL_Window *window, bool vsync) = 0;

    virtual std::uintptr_t texture_create(state &frame_state,
                                          texture_format format,
                                          const std::uint8_t *pixels,
                                          std::uint32_t width,
                                          std::uint32_t height) = 0;

    virtual void texture_destroy(std::uintptr_t handle) = 0;

    /** Writes tightly packed pixels into a sub-rectangle of a texture, in the
        same format it was created with. */
    virtual bool texture_update(state &frame_state, std::uintptr_t handle,
                                texture_format format, int x, int y,
                                std::uint32_t width, std::uint32_t height,
                                const std::uint8_t *pixels) = 0;

    virtual void begin_frame(state &frame_state, int pixel_width,
                             int pixel_height) = 0;

    /** Applies the frame state without clearing the render target, so extra
        UI layers can draw on top of an already drawn frame. */
    virtual void use_frame(state &frame_state, int pixel_width,
                           int pixel_height) = 0;

    /** Allocates the offscreen RGBA8 target frames bracketed by
        `capture_frame_begin` draw into instead of the window; drawing to the
        window continues unchanged. */
    virtual bool capture_begin(state &frame_state, int pixel_width,
                               int pixel_height) = 0;

    /** Binds and clears the capture target for one offscreen frame; false
        when no capture target exists. */
    virtual bool capture_frame_begin(state &frame_state) = 0;

    /** Closes the offscreen frame opened by `capture_frame_begin`; cheap and
        safe to call repeatedly. */
    virtual void capture_frame_end(state &frame_state) = 0;

    /** Reads the capture target back as tightly packed top-left RGBA8 rows. */
    virtual bool capture_read(state &frame_state,
                              std::vector<std::uint8_t> &pixels, int &width,
                              int &height) = 0;

    /** Releases the capture target allocated by `capture_begin`. */
    virtual void capture_end(state &frame_state) = 0;

    /** Uploads interleaved vertex and index stream data for one frame. */
    virtual bool upload_stream(state &frame_state, const void *vertices,
                               std::size_t vertex_bytes, const void *indices,
                               std::size_t index_bytes) = 0;

    virtual void use_pipeline(state &frame_state, pipeline kind,
                              int pixel_width, int pixel_height) = 0;

    virtual void set_clip(state &frame_state, std::span<const float> clip) = 0;

    /** Selects whether the next geometry samples distance fields as glyph
        coverage or textures as premultiplied images. */
    virtual void set_text_mode(state &frame_state, bool sdf) = 0;

    /** Feeds the pixel cross-fade path of the ui shader from the floats
        `crossfade_param_count` describes; an empty span turns the path off. The
        outgoing image itself reaches the shader through `bind_texture` at
        `crossfade_slot`. */
    virtual void set_crossfade(state &frame_state,
                               std::span<const float> params) = 0;

    virtual void bind_texture(state &frame_state, std::uint32_t slot,
                              std::uintptr_t handle) = 0;

    virtual void draw(state &frame_state, std::size_t first_index,
                      std::uint32_t count) = 0;

    /** Returns how many warm-up steps the backend needs before the cache is
        complete. */
    virtual std::uint32_t warmup_steps(state &frame_state) = 0;

    /** Executes one warm-up step so pipelines compile without drawing. */
    virtual void warmup_step(state &frame_state, std::uint32_t step) = 0;

    /** Loads the shader cache from disk; false when none is usable. */
    virtual bool cache_load(state &frame_state) = 0;

    virtual void cache_store(state &frame_state) = 0;

    virtual void present(state &frame_state) = 0;
};

/** Creates the backend for the current platform (D3D11 on Windows). */
std::unique_ptr<backend> create_backend();
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_BACKEND_H
