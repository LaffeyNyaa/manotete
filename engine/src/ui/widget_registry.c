#include "manotete/engine/ui/widget_registry.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define INITIAL_CAPACITY 16U

struct mano_widget_registry {
    mano_widget_id_t *ids;
    mano_widget_state_t *states;
    size_t count;
    size_t capacity;

    // Handed out when the table cannot grow, so a caller that dereferences the
    // returned state never touches NULL; the entry simply forgets its history.
    mano_widget_state_t scratch;
};

mano_widget_registry_t *mano_widget_registry_create(void) {
    mano_widget_registry_t *registry =
        calloc(1U, sizeof(mano_widget_registry_t));

    return registry;
}

void mano_widget_registry_destroy(mano_widget_registry_t *registry) {
    if (registry == NULL) {
        return;
    }

    for (size_t index = 0U; index < registry->count; index++) {
        mano_widget_state_release(&registry->states[index]);
    }

    free(registry->ids);
    free(registry->states);
    free(registry);
}

static bool grow(mano_widget_registry_t *registry) {
    const size_t capacity =
        registry->capacity == 0U ? INITIAL_CAPACITY : registry->capacity * 2U;

    mano_widget_id_t *ids =
        realloc(registry->ids, capacity * sizeof(mano_widget_id_t));

    if (ids == NULL) {
        return false;
    }

    registry->ids = ids;

    mano_widget_state_t *states =
        realloc(registry->states, capacity * sizeof(mano_widget_state_t));

    if (states == NULL) {
        return false;
    }

    registry->states = states;
    registry->capacity = capacity;
    return true;
}

mano_widget_state_t *
mano_widget_registry_state(mano_widget_registry_t *registry,
                           mano_widget_id_t id) {
    for (size_t index = 0U; index < registry->count; index++) {
        if (registry->ids[index] == id) {
            return &registry->states[index];
        }
    }

    if (registry->count >= registry->capacity && !grow(registry)) {
        memset(&registry->scratch, 0, sizeof(registry->scratch));
        return &registry->scratch;
    }

    const size_t slot = registry->count;

    registry->ids[slot] = id;
    mano_widget_state_init(&registry->states[slot]);
    registry->count++;
    return &registry->states[slot];
}

void mano_widget_registry_clear(mano_widget_registry_t *registry) {
    for (size_t index = 0U; index < registry->count; index++) {
        mano_widget_state_release(&registry->states[index]);
    }

    registry->count = 0U;
}
