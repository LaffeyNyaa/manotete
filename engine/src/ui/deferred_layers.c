#include "manotete/engine/ui/deferred_layers.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct mano_deferred_layers {
    mano_deferred_entries_t popups;
    mano_deferred_entries_t readouts;
};

static bool queue_entry(mano_deferred_entries_t *entries,
                        mano_deferred_layer_callback_t callback,
                        void *userdata) {
    if (entries->count == entries->capacity) {
        const size_t next =
            entries->capacity == 0U ? 16U : entries->capacity * 2U;

        mano_deferred_entry_t *grown =
            realloc(entries->items, next * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        entries->items = grown;
        entries->capacity = next;
    }

    entries->items[entries->count] =
        (mano_deferred_entry_t){.callback = callback, .userdata = userdata};

    entries->count++;
    return true;
}

mano_deferred_layers_t *mano_deferred_layers_create(void) {
    return calloc(1U, sizeof(mano_deferred_layers_t));
}

void mano_deferred_layers_destroy(mano_deferred_layers_t *layers) {
    if (layers == NULL) {
        return;
    }

    free(layers->popups.items);
    free(layers->readouts.items);
    free(layers);
}

void mano_deferred_layers_queue_popup(mano_deferred_layers_t *layers,
                                      mano_deferred_layer_callback_t callback,
                                      void *userdata) {
    if (layers == NULL || callback == NULL) {
        return;
    }

    (void)queue_entry(&layers->popups, callback, userdata);
}

void mano_deferred_layers_queue_readout(mano_deferred_layers_t *layers,
                                        mano_deferred_layer_callback_t callback,
                                        void *userdata) {
    if (layers == NULL || callback == NULL) {
        return;
    }

    (void)queue_entry(&layers->readouts, callback, userdata);
}

void mano_deferred_layers_take_popups(mano_deferred_layers_t *layers,
                                      mano_deferred_entries_t *out) {
    if (layers == NULL || out == NULL) {
        return;
    }

    // The swap hands the queue the block `out` held from the previous sweep,
    // so the next frame's queueing allocates nothing once it has run once.
    const mano_deferred_entries_t taken = layers->popups;

    layers->popups = *out;
    layers->popups.count = 0U;
    *out = taken;
}

void mano_deferred_layers_take_readouts(mano_deferred_layers_t *layers,
                                        mano_deferred_entries_t *out) {
    if (layers == NULL || out == NULL) {
        return;
    }

    const mano_deferred_entries_t taken = layers->readouts;

    layers->readouts = *out;
    layers->readouts.count = 0U;
    *out = taken;
}

void mano_deferred_layers_clear_popups(mano_deferred_layers_t *layers) {
    if (layers == NULL) {
        return;
    }

    layers->popups.count = 0U;
}

bool mano_deferred_layers_has_popups(const mano_deferred_layers_t *layers) {
    return layers != NULL && layers->popups.count > 0U;
}

void mano_deferred_entries_release(mano_deferred_entries_t *entries) {
    if (entries == NULL) {
        return;
    }

    free(entries->items);
    memset(entries, 0, sizeof(*entries));
}
