#ifndef MANO_ENGINE_UI_DEFERRED_LAYERS_TYPES_H
#define MANO_ENGINE_UI_DEFERRED_LAYERS_TYPES_H

#include <stddef.h>

/// Callbacks painted after the screen, in front of the screen cover, or both.
/// A plain function pointer plus an opaque context keeps the callback
/// independent of any particular screen: the context is whatever the queueing
/// screen needs to paint its layer and stays owned by that screen.
typedef void (*mano_deferred_layer_callback_t)(void *userdata);

/// One queued layer: the callback and the context it is invoked with.
typedef struct mano_deferred_entry {
    mano_deferred_layer_callback_t callback;
    void *userdata;
} mano_deferred_entry_t;

/// A growable list of queued layers, swapped out for a sweep; the caller owns
/// the block after `take` and returns it with `release`.
typedef struct mano_deferred_entries {
    mano_deferred_entry_t *items;
    size_t count;
    size_t capacity;
} mano_deferred_entries_t;

#endif // MANO_ENGINE_UI_DEFERRED_LAYERS_TYPES_H
