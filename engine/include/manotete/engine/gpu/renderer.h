#ifndef MANO_ENGINE_GPU_RENDERER_H
#define MANO_ENGINE_GPU_RENDERER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/renderer_types.h"

/// Renders the interface through the platform backend (D3D11 on Windows,
/// OpenGL on Linux, GLES on Android). The handle is opaque; it owns the
/// backend state, the texture table and the 1x1 transparent fallback texture
/// every unresolved texture id is bound to.
typedef struct mano_renderer mano_renderer_t;

/// Creates a renderer on `config->window`; the handle owns nothing of the
/// window, which must outlive it.
/// @param config Window and vertical sync; `window` must not be NULL.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_renderer_destroy`.
/// @return OK, ERR_INVALID for a NULL config, out parameter or window,
/// ERR_UNSUPPORTED when this platform has no rendering backend, ERR_STATE when
/// the backend cannot initialize or its 1x1 fallback texture cannot be created,
/// or ERR_ALLOC.
mano_status_t mano_renderer_create(const mano_renderer_config_t *config,
                                   mano_renderer_t **out);

/// Releases every texture the backend still holds, tears the backend down and
/// releases the handle; NULL is a no-op.
void mano_renderer_destroy(mano_renderer_t *renderer);

/// @return The window the renderer draws into, or NULL for a NULL handle;
/// borrowed.
SDL_Window *mano_renderer_window(const mano_renderer_t *renderer);

/// Creates a texture from premultiplied RGBA8 pixels, the format used by every
/// image the UI draws. The pixels are copied before the call returns.
/// @return The texture id, or `MANO_TEXTURE_NONE` when the size
/// or pixel data is invalid, the texture exceeds the byte or device limit, or
/// the backend rejects it.
mano_texture_id_t mano_renderer_texture_create_rgba8(mano_renderer_t *renderer,
                                                     const uint8_t *pixels,
                                                     mano_pixel_size_t surface);

/// Creates a single-channel texture, the format the glyph atlas stores its
/// distance fields in.
/// @return The texture id, or `MANO_TEXTURE_NONE` on the same
/// failures as `texture_create_rgba8`.
mano_texture_id_t mano_renderer_texture_create_r8(mano_renderer_t *renderer,
                                                  const uint8_t *pixels,
                                                  mano_pixel_size_t surface);

/// Writes single-channel texels into a sub-rectangle of a texture; rows are
/// tightly packed and only `region.width` bytes long. A NULL renderer, an
/// unknown id, a region outside the texture or empty pixels logs an error and
/// leaves the texture untouched.
void mano_renderer_texture_update_r8(mano_renderer_t *renderer,
                                     mano_texture_id_t id,
                                     mano_texture_rect_t region,
                                     const uint8_t *pixels);

/// Destroys the texture and retires its id; an unknown id or NULL renderer is
/// a no-op. The next batch that names `id` binds the transparent fallback.
void mano_renderer_texture_destroy(mano_renderer_t *renderer,
                                   mano_texture_id_t id);

/// @return The texture width and height in device pixels, or zeroes for a
/// NULL renderer or an unknown id.
mano_pixel_size_t mano_renderer_texture_size(const mano_renderer_t *renderer,
                                             mano_texture_id_t id);

/// Clears the frame and sets up rendering state.
void mano_renderer_begin_frame(mano_renderer_t *renderer,
                               mano_pixel_size_t surface);

/// Sets up render state for an extra UI pass on top of the current frame
/// without clearing the screen.
void mano_renderer_draw_ui_prepare(mano_renderer_t *renderer,
                                   mano_pixel_size_t surface);

/// Allocates the offscreen RGBA8 target video export renders into, at the
/// given pixel size. Drawing to the window continues unchanged; only the
/// frames bracketed by `capture_frame_begin` and `capture_frame_end` go
/// offscreen, because the visible window must keep animating for the whole
/// duration of an export.
/// @return OK, or ERR_STATE when no backend is ready or the target cannot be
/// allocated.
mano_status_t mano_renderer_capture_begin(mano_renderer_t *renderer,
                                          mano_pixel_size_t surface);

/// Binds and clears the capture target for one offscreen frame; the following
/// draws and `draw_ui_prepare` target it until `capture_frame_end`.
/// @return OK, or ERR_STATE when no backend or capture target is ready.
mano_status_t mano_renderer_capture_frame_begin(mano_renderer_t *renderer);

/// Closes the offscreen frame opened by `capture_frame_begin`, so the
/// following frames render to the window again; cheap and safe to call
/// repeatedly.
void mano_renderer_capture_frame_end(mano_renderer_t *renderer);

/// Copies the last captured frame back as tightly packed top-left RGBA8 rows.
/// @param renderer Renderer handle.
/// @param surface Receives the captured pixel size on success; unchanged on
/// failure.
/// @return OK and the pixels, which the caller releases with `free`;
/// ERR_INVALID for a NULL renderer or out parameter, ERR_STATE when no capture
/// frame was drawn, or ERR_ALLOC. NULL/0 accompanies every failure.
mano_bytes_result_t mano_renderer_capture_read(mano_renderer_t *renderer,
                                               mano_pixel_size_t *surface);

/// Releases the capture target; safe when none is active.
void mano_renderer_capture_end(mano_renderer_t *renderer);

/// Uploads interleaved vertex and index stream data for one frame.
/// @return OK, or ERR_STATE when the backend is not ready or the upload
/// cannot be allocated.
mano_status_t mano_renderer_draw_ui_upload(mano_renderer_t *renderer,
                                           const void *vertices,
                                           size_t vertex_bytes,
                                           const void *indices,
                                           size_t index_bytes);

/// Selects the pipeline and its screen size for the following draws.
void mano_renderer_draw_ui_pipeline(mano_renderer_t *renderer,
                                    mano_pipeline_t kind,
                                    mano_pixel_size_t surface);

/// @param clip Clip rectangle in device pixels as x, y, width, height; fewer
/// than four floats leaves the missing sides zero.
void mano_renderer_draw_ui_clip(mano_renderer_t *renderer, const float *clip,
                                size_t clip_count);

/// @param sdf Whether the following geometry samples a distance field as glyph
/// coverage.
void mano_renderer_draw_ui_text_mode(mano_renderer_t *renderer, bool sdf);

/// Binds the texture the following draws sample; an id that is no longer
/// resolved binds a transparent fallback so nothing is painted with a stale
/// texture. UI batches share the one sampled slot.
void mano_renderer_draw_ui_texture(mano_renderer_t *renderer,
                                   mano_texture_id_t id);

/// Binds the outgoing image of a pixel cross-fade and feeds the blend:
/// `params` is the layout `MANO_CROSSFADE_PARAM_COUNT`
/// describes. A count other than that turns the cross-fade path off again,
/// which every ordinary batch asks for; an id that is no longer resolved binds
/// the transparent fallback, so that side paints nothing.
void mano_renderer_draw_ui_crossfade(mano_renderer_t *renderer,
                                     mano_texture_id_t previous,
                                     const float *params, size_t param_count);

/// Draws `count` triangles from `first_index`.
void mano_renderer_draw_ui_triangles(mano_renderer_t *renderer,
                                     size_t first_index, uint32_t count);

/// Presents the frame to the window.
void mano_renderer_present(mano_renderer_t *renderer);

/// @return True while the compiling-shaders screen should stay up; false for a
/// NULL handle.
bool mano_renderer_shader_cache_pending(const mano_renderer_t *renderer);

/// Runs one warm-up step, or stores the cache once no step remains.
/// @return True while warm-up steps remain; false once the loading screen can
/// close.
bool mano_renderer_shader_cache_advance(mano_renderer_t *renderer);

/// @return Warm-up progress counters for the compiling-shaders screen; zeroes
/// for a NULL handle.
mano_shader_cache_status_t
mano_renderer_shader_cache_progress(const mano_renderer_t *renderer);

#endif // MANO_ENGINE_GPU_RENDERER_H
