#ifndef MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H
#define MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H

#if !defined(_WIN32)

#include <stdbool.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/gl_api_types.h"

/// Resolves every OpenGL entry point the renderer needs into `api` for the
/// current context. SDL asks the platform's GL loader, so desktop GL and GLES
/// resolve without the engine touching EGL or GLX directly. A missing entry
/// point is logged and left NULL.
/// @param api Table to fill; must not be NULL.
/// @return OK when every entry point resolved, ERR_STATE when at least one is
/// missing, ERR_INVALID for a NULL table.
mano_status_t mano_gl_function_loader_load(mano_gl_api_t *api);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H
