#ifndef MANOTETE_ENGINE_GPU_GL_CAPTURE_H
#define MANOTETE_ENGINE_GPU_GL_CAPTURE_H

#include <cstdint>
#include <vector>

#include "manotete/engine/gpu/gl_api.h"
#include "manotete/engine/gpu/renderer.h"

namespace manotete::engine::gpu::gl_detail {
/// The offscreen colour target a capture draws into instead of the window: it
/// exists from `capture_surface_begin` until `capture_surface_release`, and
/// only the frames drawn while `frame_bound` is set land in it.
/// The driver texture limit plus the pixel size a capture target is created
/// for; the limit caps the backend's own ceiling.
struct capture_request {
    int max_texture_size = 0;
    int width = 0;
    int height = 0;
};

class capture_surface {
  public:
    std::uint32_t framebuffer = 0;
    std::uint32_t texture = 0;
    int width = 0;
    int height = 0;
    bool active = false;
    bool frame_bound = false;
    bool drawn = false;

    /// Allocates the framebuffer and its RGBA8 texture for `request`'s pixel
    /// size, replacing any earlier surface; false when the size is out of range
    /// or a step fails.
    bool begin(gl::functions &api, const capture_request &request);

    /// Releases the framebuffer and the texture and clears the surface flags;
    /// safe when nothing was allocated.
    void release(gl::functions &api);

    /// Reads the frame drawn into the surface back as tightly packed top-left
    /// RGBA8 rows; false when no frame was drawn. The reported size lands in
    /// `reported`.
    /// @throws std::bad_alloc when a container or string grows.
    bool read(gl::functions &api, std::vector<std::uint8_t> &pixels,
              pixel_size &reported);
};
} // namespace manotete::engine::gpu::gl_detail

#endif // MANOTETE_ENGINE_GPU_GL_CAPTURE_H
