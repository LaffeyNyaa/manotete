#ifndef MANOTETE_ENGINE_GPU_GL_CAPTURE_TYPES_H
#define MANOTETE_ENGINE_GPU_GL_CAPTURE_TYPES_H

namespace manotete::engine::gpu::gl_detail {
/// The driver texture limit plus the pixel size a capture target is created
/// for; the limit caps the backend's own ceiling.
struct capture_request {
    int max_texture_size = 0;
    int width = 0;
    int height = 0;
};
} // namespace manotete::engine::gpu::gl_detail

#endif // MANOTETE_ENGINE_GPU_GL_CAPTURE_TYPES_H
