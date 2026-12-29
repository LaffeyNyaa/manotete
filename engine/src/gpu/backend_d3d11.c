#include "manotete/engine/gpu/d3d11_backend.h"

#if defined(_WIN32)

#include "manotete/engine/gpu/backend.h"

const mano_backend_ops_t *mano_backend_platform_ops(void) {
    return &mano_d3d11_ops;
}

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_backend_d3d11_stub;

#endif
