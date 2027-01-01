#ifndef MANO_ENGINE_GPU_GL_CAPTURE_RESOURCES_H
#define MANO_ENGINE_GPU_GL_CAPTURE_RESOURCES_H

#if !defined(_WIN32)

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/gl_api_types.h"

/// Allocates the OpenGL resources a capture surface is made of: the RGBA8
/// texture it draws into and the framebuffer that texture is attached to.
/// Each factory writes its out parameter only when the resource was created
/// whole, so the caller never has to release a half-built pair.

/// Logs a failed allocation the way every GL resource failure is reported.
/// @param pixel_width Requested surface width, for the message.
/// @param pixel_height Requested surface height, for the message.
void mano_gl_capture_resources_log_create_failed(int pixel_width,
                                                 int pixel_height);

/// Creates and configures the surface's RGBA8 texture, leaving it unbound.
/// @param api Entry points of the current context; must not be NULL.
/// @param pixel_width Texture width in pixels; must be positive.
/// @param pixel_height Texture height in pixels; must be positive.
/// @param texture Receives the texture name on success; untouched on failure.
/// @return OK, or ERR_STATE when the driver reports no texture or an upload
/// error.
mano_status_t mano_gl_capture_resources_create_texture(const mano_gl_api_t *api,
                                                       int pixel_width,
                                                       int pixel_height,
                                                       uint32_t *texture);

/// Creates the surface's framebuffer and attaches `texture` as the colour
/// attachment, leaving it unbound.
/// @param api Entry points of the current context; must not be NULL.
/// @param texture Texture attached as the colour attachment.
/// @param pixel_width Width reported with an incomplete target.
/// @param pixel_height Height reported with an incomplete target.
/// @param framebuffer Receives the framebuffer name on success; untouched on
/// failure.
/// @return OK, or ERR_STATE when the driver reports no framebuffer or an
/// incomplete one.
mano_status_t mano_gl_capture_resources_create_target(const mano_gl_api_t *api,
                                                      uint32_t texture,
                                                      int pixel_width,
                                                      int pixel_height,
                                                      uint32_t *framebuffer);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_CAPTURE_RESOURCES_H
