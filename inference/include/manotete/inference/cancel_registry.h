#ifndef MANO_INFERENCE_CANCEL_REGISTRY_H
#define MANO_INFERENCE_CANCEL_REGISTRY_H

#include <stdbool.h>

#include "manotete/inference/api_types.h"

/// Holds the cancellation probe for the calling thread, so a load the game
/// abandoned stops without a second thread reaching into the load's state. A
/// callback is installed for the duration of one module call and cleared when
/// the call returns.
typedef struct mano_cancel_registry mano_cancel_registry_t;

/// @return The calling thread's registry; it is a thread-local zero-initialised
/// static, so it always exists and needs no releasing.
mano_cancel_registry_t *mano_cancel_registry_instance(void);

/// Installs the probe the calling thread polls; a NULL callback clears it.
/// @param registry Registry of the calling thread.
/// @param callback Probe invoked to test cancellation, or NULL to clear.
/// @param userdata Opaque value handed back to `callback`.
void mano_cancel_registry_install(mano_cancel_registry_t *registry,
                                  mano_cancelled_fn_t callback, void *userdata);

/// @return True when the installed probe reports cancellation; false when none
/// is installed.
bool mano_cancel_registry_cancelled(const mano_cancel_registry_t *registry);

#endif // MANO_INFERENCE_CANCEL_REGISTRY_H
