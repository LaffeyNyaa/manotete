#include "manotete/inference/cancel_registry.h"

#include <stddef.h>

/// The probe one thread installed for its current load. The type is opaque
/// outside this file because only the thread that owns it may touch it.
struct mano_cancel_registry {
    mano_cancelled_fn_t callback;
    void *userdata;
};

// The probe belongs to the thread running the load, so a cancelled load never
// needs a second thread to reach into the load's state.
static _Thread_local mano_cancel_registry_t g_registry;

mano_cancel_registry_t *mano_cancel_registry_instance(void) {
    return &g_registry;
}

void mano_cancel_registry_install(mano_cancel_registry_t *registry,
                                  mano_cancelled_fn_t callback,
                                  void *userdata) {
    if (registry == NULL) {
        return;
    }

    registry->callback = callback;
    registry->userdata = userdata;
}

bool mano_cancel_registry_cancelled(const mano_cancel_registry_t *registry) {
    if (registry == NULL || registry->callback == NULL) {
        return false;
    }

    return registry->callback(registry->userdata);
}
