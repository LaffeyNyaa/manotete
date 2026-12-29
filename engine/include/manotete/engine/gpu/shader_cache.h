#ifndef MANO_ENGINE_GPU_SHADER_CACHE_H
#define MANO_ENGINE_GPU_SHADER_CACHE_H

#include "manotete/engine/core/text_result_types.h"

/// Resolves the directory the shader cache is stored in and makes sure it
/// exists: `cache/shaders` inside the platform preference directory.
/// @return OK and the directory text, which the caller frees; OK with an empty
/// text when no writable preference directory is available; ERR_IO when the
/// platform cannot resolve the preference directory; or ERR_ALLOC.
mano_text_result_t mano_shader_cache_directory(void);

/// Removes everything inside the shader cache directory and recreates it
/// empty, then logs `logShaderCacheCleared`. Does nothing when no writable
/// directory is available.
void mano_shader_cache_clear(void);

#endif // MANO_ENGINE_GPU_SHADER_CACHE_H
