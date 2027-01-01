#ifndef MANO_ENGINE_GPU_BACKEND_H
#define MANO_ENGINE_GPU_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/backend_types.h"
#include "manotete/engine/gpu/renderer_types.h"

/// One platform's rendering backend behind the public renderer. The function
/// table replaces C++ virtual dispatch: `create` allocates the platform state,
/// every other entry point receives it as its first argument after the
/// renderer handle, and `destroy` releases it. The renderer selects the table
/// for its platform at build time; a machine without a backend sees a NULL
/// table and `create` reports failure.
///
/// A table must fill every entry: the renderer checks the table for gaps when
/// it is created and reports ERR_UNSUPPORTED instead of calling a NULL slot,
/// so a backend cannot be half-implemented by accident.
typedef struct {
    /// Allocates the platform state; returns NULL when it cannot allocate.
    void *(*create)(void);

    /// Releases the state returned by `create`; receives NULL when creation
    /// failed. The state owns its COM objects and releases them here.
    void (*destroy)(void *state);

    /// Creates the device and framebuffers for `window` and the requested
    /// vertical sync. Writes the backend's limits and cache status into `out`.
    /// @return True when the backend is ready to draw.
    bool (*initialize)(void *state, SDL_Window *window, bool vsync,
                       mano_backend_capabilities_t *out);

    /// Creates a texture from `pixels` and returns its backend handle, or 0
    /// when the device rejects it.
    uintptr_t (*texture_create)(void *state, mano_texture_format_t format,
                                const uint8_t *pixels, uint32_t width,
                                uint32_t height);

    /// Releases a texture handle returned by `texture_create`.
    void (*texture_destroy)(void *state, uintptr_t handle);

    /// Writes tightly packed pixels into `region` of `handle`, in the same
    /// format the texture was created with.
    /// @return OK, or ERR_STATE when the handle or region is invalid.
    mano_status_t (*texture_update)(void *state, uintptr_t handle,
                                    mano_texture_format_t format,
                                    mano_texture_rect_t region,
                                    const uint8_t *pixels);

    /// Clears the frame and sets up rendering state.
    void (*begin_frame)(void *state, mano_pixel_size_t surface);

    /// Applies the frame state without clearing the render target, so extra UI
    /// layers can draw on top of an already drawn frame.
    void (*use_frame)(void *state, mano_pixel_size_t surface);

    /// Allocates the offscreen RGBA8 target frames bracketed by
    /// `capture_frame_begin` draw into instead of the window; drawing to the
    /// window continues unchanged.
    /// @return OK, or ERR_STATE when the target cannot be allocated.
    mano_status_t (*capture_begin)(void *state, mano_pixel_size_t surface);

    /// @return OK, or ERR_STATE when no capture target exists.
    mano_status_t (*capture_frame_begin)(void *state);

    /// Closes the offscreen frame opened by `capture_frame_begin`; cheap and
    /// safe to call repeatedly.
    void (*capture_frame_end)(void *state);

    /// Reads the capture target back as tightly packed top-left RGBA8 rows.
    /// @param state Backend state.
    /// @param surface Receives the captured pixel size on success; unchanged
    /// on failure.
    /// @return OK and the pixels, which the caller releases with `free`;
    /// NULL/0 accompanies every failure.
    mano_bytes_result_t (*capture_read)(void *state,
                                        mano_pixel_size_t *surface);

    /// Releases the capture target allocated by `capture_begin`.
    void (*capture_end)(void *state);

    /// Uploads interleaved vertex and index stream data for one frame.
    /// @return OK, or ERR_STATE when the stream cannot be uploaded.
    mano_status_t (*upload_stream)(void *state, const void *vertices,
                                   size_t vertex_bytes, const void *indices,
                                   size_t index_bytes);

    /// Selects the pipeline and its per-frame screen size.
    void (*use_pipeline)(void *state, mano_pipeline_t kind,
                         mano_pixel_size_t surface);

    /// Sets the clip rectangle as device pixels `x, y, width, height`.
    void (*set_clip)(void *state, const float *rect, size_t rect_count);

    /// Selects whether the next geometry samples distance fields as glyph
    /// coverage or textures as premultiplied images.
    void (*set_text_mode)(void *state, bool sdf);

    /// Feeds the pixel cross-fade path of the ui shader from the floats
    /// `MANO_CROSSFADE_PARAM_COUNT` describes; a NULL `params`
    /// turns the path off. The outgoing image itself reaches the shader
    /// through `bind_texture` at `MANO_CROSSFADE_SLOT`.
    void (*set_crossfade)(void *state, const float *params, size_t param_count);

    /// Leaves the cross-fade path off and its slot reading `fallback_handle`:
    /// the ui shader references both samplers whether or not a batch blends.
    void (*clear_crossfade)(void *state, uintptr_t fallback_handle);

    /// Binds the texture view a pixel shader slot samples.
    void (*bind_texture)(void *state, mano_texture_binding_t binding);

    /// Draws `count` indices starting at `first_index`.
    void (*draw)(void *state, size_t first_index, uint32_t count);

    /// @return How many warm-up steps the backend needs before the cache is
    /// complete.
    uint32_t (*warmup_steps)(const void *state);

    /// Executes one warm-up step so pipelines compile without drawing.
    void (*warmup_step)(void *state, uint32_t step);

    /// @return OK when a usable shader cache exists, an error code otherwise.
    mano_status_t (*cache_load)(void *state);

    /// Writes the shader cache after a completed warm-up.
    void (*cache_store)(void *state);

    /// Presents the back buffer to the window.
    void (*present)(void *state);
} mano_backend_ops_t;

/// The backend for the current platform: D3D11 on Windows, and OpenGL (GLES on
/// Android) everywhere else.
/// @return The platform's table, or NULL when this platform has none.
const mano_backend_ops_t *mano_backend_platform_ops(void);

#endif // MANO_ENGINE_GPU_BACKEND_H
