#ifndef MANO_ENGINE_GPU_BACKEND_CAPABILITIES_H
#define MANO_ENGINE_GPU_BACKEND_CAPABILITIES_H

#include <stdbool.h>

/// What the initialized backend reports to the renderer: its texture size
/// ceiling and whether the shader cache still needs a warm-up pass.
typedef struct mano_backend_capabilities {
    bool created;
    int max_texture_size;
    bool shader_cache_pending;
} mano_backend_capabilities_t;

#endif // MANO_ENGINE_GPU_BACKEND_CAPABILITIES_H
