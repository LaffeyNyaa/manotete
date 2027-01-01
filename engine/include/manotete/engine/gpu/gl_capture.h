#ifndef MANO_ENGINE_GPU_GL_CAPTURE_H
#define MANO_ENGINE_GPU_GL_CAPTURE_H

#if !defined(_WIN32)

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/gpu/gl_api_types.h"
#include "manotete/engine/gpu/gl_capture_types.h"
#include "manotete/engine/gpu/renderer_types.h"

/// The offscreen colour target a capture draws into instead of the window: it
/// exists from `begin` until `release`, and only the frames drawn while
/// `frame_bound` is set land in it. The handle is opaque; it owns its
/// framebuffer and RGBA8 texture.
typedef struct mano_gl_capture_surface mano_gl_capture_surface_t;

/// Allocates an inactive capture surface.
/// @return The new handle, or NULL when it cannot be allocated.
mano_gl_capture_surface_t *mano_gl_capture_surface_create(void);

/// Releases the framebuffer and texture and then the handle; NULL is a no-op.
void mano_gl_capture_surface_destroy(mano_gl_capture_surface_t *surface);

/// Allocates the framebuffer and its RGBA8 texture for `request`'s pixel size,
/// replacing any earlier surface.
/// @param surface Capture surface handle.
/// @param api Entry points of the current context.
/// @param request Driver texture limit and the pixel size to allocate.
/// @return OK, or ERR_STATE when the size is out of range or a step fails.
mano_status_t mano_gl_capture_surface_begin(mano_gl_capture_surface_t *surface,
                                            const mano_gl_api_t *api,
                                            mano_gl_capture_request_t request);

/// Releases the framebuffer and the texture and clears the surface flags; safe
/// when nothing was allocated.
void mano_gl_capture_surface_release(mano_gl_capture_surface_t *surface,
                                     const mano_gl_api_t *api);

/// Reads the frame drawn into the surface back as tightly packed top-left
/// RGBA8 rows.
/// @param surface Capture surface handle.
/// @param api Entry points of the current context.
/// @param reported Receives the captured pixel size on success; unchanged on
/// failure.
/// @return OK and the pixels, which the caller releases with `free`;
/// ERR_INVALID for a NULL argument, ERR_STATE when no frame was drawn or the
/// GL readback reported an error, or ERR_ALLOC. NULL/0 accompanies every
/// failure.
mano_bytes_result_t
mano_gl_capture_surface_read(mano_gl_capture_surface_t *surface,
                             const mano_gl_api_t *api,
                             mano_pixel_size_t *reported);

/// @return True once `begin` allocated the capture target.
bool mano_gl_capture_surface_active(const mano_gl_capture_surface_t *surface);

/// @return True while a capture frame is bound to the surface.
bool mano_gl_capture_surface_frame_bound(
    const mano_gl_capture_surface_t *surface);

/// @return The capture target's framebuffer name, or 0 while inactive.
uint32_t
mano_gl_capture_surface_framebuffer(const mano_gl_capture_surface_t *surface);

/// @return The capture target size, or zeroes for a NULL or inactive surface.
mano_pixel_size_t
mano_gl_capture_surface_size(const mano_gl_capture_surface_t *surface);

/// Marks the frames drawn next as capture frames, so the backend binds this
/// framebuffer.
/// @return OK, or ERR_STATE when no capture target exists.
mano_status_t
mano_gl_capture_surface_frame_begin(mano_gl_capture_surface_t *surface);

/// Closes the offscreen frame opened by `frame_begin`; safe to call
/// repeatedly.
void mano_gl_capture_surface_frame_end(mano_gl_capture_surface_t *surface);

/// Records whether a frame has been drawn into the capture target, which gates
/// `read`: a target that never received a frame has nothing to read back.
/// `begin` clears the flag.
void mano_gl_capture_surface_mark_drawn(mano_gl_capture_surface_t *surface,
                                        bool drawn);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_CAPTURE_H
