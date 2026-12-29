#ifndef MANO_ENGINE_GPU_GL_BACKEND_H
#define MANO_ENGINE_GPU_GL_BACKEND_H

#if !defined(_WIN32)

#include "manotete/engine/gpu/backend.h"

/// The OpenGL backend table, defined in `gl_backend.c`. The GL entry points,
/// the UI program, the stream buffers, the uniform blocks, the capture target
/// and the program cache live behind the opaque state pointer the table's
/// `create` returns; `backend_gl.c` selects this table on the platforms that
/// draw with OpenGL or GLES through `mano_backend_platform_ops` and nothing
/// else reaches it directly.
extern const mano_backend_ops_t mano_gl_ops;

#endif // !defined(_WIN32)

#endif // MANO_ENGINE_GPU_GL_BACKEND_H
