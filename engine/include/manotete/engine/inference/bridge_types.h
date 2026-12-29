#ifndef MANO_ENGINE_INFERENCE_BRIDGE_TYPES_H
#define MANO_ENGINE_INFERENCE_BRIDGE_TYPES_H

#include "manotete/engine/core/status.h"

/// Translation backed by the shared inference library. The handle is opaque;
/// it owns the loaded module, the module's session and the resolved model
/// path, and releases them when destroyed.
typedef struct mano_bridge mano_bridge_t;

/// Result of opening a translation-only session: on OK `bridge` is the new
/// handle, released with `mano_bridge_destroy`; it is
/// NULL when `status` is not OK.
typedef struct mano_bridge_result {
    mano_status_t status;
    mano_bridge_t *bridge;
} mano_bridge_result_t;

#endif // MANO_ENGINE_INFERENCE_BRIDGE_TYPES_H
