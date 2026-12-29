#include "manotete/engine/gpu/gl_backend.h"

#if !defined(_WIN32)

#include "manotete/engine/gpu/backend.h"

const mano_backend_ops_t *mano_backend_platform_ops(void) {
    return &mano_gl_ops;
}

#else

// OpenGL is only compiled on the platforms that draw with it; the declaration
// keeps this translation unit non-empty elsewhere.
extern int mano_backend_gl_stub;

#endif
