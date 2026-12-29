#ifndef MANO_ENGINE_GPU_GL_CAPTURE_TYPES_H
#define MANO_ENGINE_GPU_GL_CAPTURE_TYPES_H

#if !defined(_WIN32)

/// The driver texture limit plus the pixel size a capture target is created
/// for; the limit caps the backend's own ceiling.
typedef struct mano_gl_capture_request {
    int max_texture_size;
    int width;
    int height;
} mano_gl_capture_request_t;

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_CAPTURE_TYPES_H
