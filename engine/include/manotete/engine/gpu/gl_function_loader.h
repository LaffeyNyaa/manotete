#ifndef MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H
#define MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H

#if !defined(_WIN32)

#include <stdbool.h>

#include "manotete/engine/gpu/gl_api_types.h"

/// Resolves every OpenGL entry point the renderer needs into `api` for the
/// current context. SDL asks the platform's GL loader, so desktop GL and GLES
/// resolve without the engine touching EGL or GLX directly. A missing entry
/// point is logged and left NULL.
/// @param api Table to fill; must not be NULL.
/// @return False when at least one GL entry point is missing.
bool mano_gl_function_loader_load(mano_gl_api_t *api);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_FUNCTION_LOADER_H
