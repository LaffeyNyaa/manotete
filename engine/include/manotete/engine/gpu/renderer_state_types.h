#ifndef MANO_ENGINE_GPU_RENDERER_STATE_TYPES_H
#define MANO_ENGINE_GPU_RENDERER_STATE_TYPES_H

#include <stdint.h>

#include "manotete/engine/gpu/renderer_types.h"

/// One live texture's renderer-side identity and its backend view handle.
typedef struct mano_texture_slot {
    mano_texture_id_t id;
    uintptr_t handle;
    int width;
    int height;
    mano_texture_format_t format;
} mano_texture_slot_t;

#endif // MANO_ENGINE_GPU_RENDERER_STATE_TYPES_H
