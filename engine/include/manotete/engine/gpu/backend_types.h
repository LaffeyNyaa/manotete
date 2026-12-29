#ifndef MANO_ENGINE_GPU_BACKEND_TYPES_H
#define MANO_ENGINE_GPU_BACKEND_TYPES_H

#include <stdint.h>

/// One pixel-shader texture binding: the slot it fills and the view handle it
/// carries.
typedef struct mano_texture_binding {
    uint32_t slot;
    uintptr_t handle;
} mano_texture_binding_t;

#endif // MANO_ENGINE_GPU_BACKEND_TYPES_H
