#ifndef MANO_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H
#define MANO_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H

#include <stdbool.h>

#include <EGL/egl.h>

#include "manotete/inference/status.h"

/// Reference-counts EGL displays so one process initialises and terminates
/// each display exactly once across backend instances.
typedef struct mano_infer_egl_display_registry
    mano_infer_egl_display_registry_t;

/// @return The process-wide registry, created on first use.
mano_infer_egl_display_registry_t *
mano_infer_egl_display_registry_instance(void);

/// @param display EGL display to initialise or add a user to.
/// @return OK when the display is usable, ERR_STATE when initialisation fails
/// or ERR_ALLOC when the registry cannot grow.
mano_status_t mano_infer_egl_display_registry_acquire(
    mano_infer_egl_display_registry_t *registry, EGLDisplay display);

/// @param display EGL display to release; ignores `EGL_NO_DISPLAY`.
void mano_infer_egl_display_registry_release(
    mano_infer_egl_display_registry_t *registry, EGLDisplay display);

#endif // MANO_INFERENCE_GPU_EGL_DISPLAY_REGISTRY_H
