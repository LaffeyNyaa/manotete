#ifndef MANO_ENGINE_PLATFORM_PATHS_H
#define MANO_ENGINE_PLATFORM_PATHS_H

#include "manotete/engine/core/text_result_types.h"

/// Reads the writable directory for saves, settings and caches.
/// @return OK and the owned path, which the caller frees; a pref path already
/// ends with the platform's separator. ERR_IO when the platform cannot provide
/// one, or ERR_ALLOC.
mano_text_result_t mano_paths_pref_directory(void);

#endif // MANO_ENGINE_PLATFORM_PATHS_H
