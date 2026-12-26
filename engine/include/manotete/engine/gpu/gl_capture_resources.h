#ifndef MANOTETE_ENGINE_GPU_GL_CAPTURE_RESOURCES_H
#define MANOTETE_ENGINE_GPU_GL_CAPTURE_RESOURCES_H

#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/gl_capture.h"

namespace manotete::engine::gpu::detail {
/// Allocates the OpenGL resources a capture surface is made of: the RGBA8
/// texture it draws into and the framebuffer that texture is attached to.
struct gl_capture_resources {
    /// Logs a failed allocation the way every GL resource failure is reported.
    /// @param pixel_width Requested surface width, for the message.
    /// @param pixel_height Requested surface height, for the message.
    static void log_create_failed(int pixel_width, int pixel_height);

    /// Creates and configures the surface's RGBA8 texture, leaving it unbound.
    /// @param api Entry points of the current context.
    /// @param surface Surface whose size is read and whose `texture` is filled.
    /// @param pixel_width Texture width in pixels; must be positive.
    /// @param pixel_height Texture height in pixels; must be positive.
    /// @return False when the driver reports no texture or an upload error.
    static bool create_texture(gl::functions &api,
                               gl_detail::capture_surface &surface,
                               int pixel_width, int pixel_height);

    /// Creates the surface's framebuffer and attaches its texture as the colour
    /// attachment, leaving it unbound.
    /// @param api Entry points of the current context.
    /// @param surface Surface whose `texture` is attached and whose
    /// `framebuffer` is filled.
    /// @param pixel_width Width reported with an incomplete target.
    /// @param pixel_height Height reported with an incomplete target.
    /// @return False when the driver reports no framebuffer or an incomplete
    /// one.
    static bool create_target(gl::functions &api,
                              gl_detail::capture_surface &surface,
                              int pixel_width, int pixel_height);
};
} // namespace manotete::engine::gpu::detail

#endif // MANOTETE_ENGINE_GPU_GL_CAPTURE_RESOURCES_H
