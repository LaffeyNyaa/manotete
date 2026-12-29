#ifndef MANO_ENGINE_UI_DEFERRED_LAYERS_H
#define MANO_ENGINE_UI_DEFERRED_LAYERS_H

#include <stdbool.h>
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

/// The per-frame layer queues. The handle is opaque and owned by
/// `mano_frame_t`.
typedef struct mano_deferred_layers mano_deferred_layers_t;

/// @return Empty queues, or NULL when they cannot be allocated.
mano_deferred_layers_t *mano_deferred_layers_create(void);

/// Releases `layers` and the queued entries it still holds; NULL is a no-op.
void mano_deferred_layers_destroy(mano_deferred_layers_t *layers);

/// Queues a popup such as a dropdown panel, drawn after the screen it belongs
/// to.
/// @param layers Queue to append to.
/// @param callback Layer painter; a NULL callback is ignored.
/// @param userdata Context handed back to `callback`; may be NULL.
void mano_deferred_layers_queue_popup(mano_deferred_layers_t *layers,
                                      mano_deferred_layer_callback_t callback,
                                      void *userdata);

/// Queues a readout drawn in front of the screen cover, after the cover has
/// painted and with pointer input switched off.
/// @param layers Queue to append to.
/// @param callback Layer painter; a NULL callback is ignored.
/// @param userdata Context handed back to `callback`; may be NULL.
void mano_deferred_layers_queue_readout(mano_deferred_layers_t *layers,
                                        mano_deferred_layer_callback_t callback,
                                        void *userdata);

/// Swaps the queued popups into `out` for a sweep; popups may queue further
/// popups while they run, so each sweep draws a layer above the previous one
/// instead of invalidating the list being iterated. The block `out` held is
/// kept by the queue for the next round, so a caller clears `out` and passes
/// the same value again.
/// @param layers Queue to drain.
/// @param out Receives the queued popups; a NULL `out` drains nothing.
void mano_deferred_layers_take_popups(mano_deferred_layers_t *layers,
                                      mano_deferred_entries_t *out);

/// Swaps the queued readouts into `out` for a sweep, on the same terms as
/// `take_popups`.
/// @param layers Queue to drain.
/// @param out Receives the queued readouts; a NULL `out` drains nothing.
void mano_deferred_layers_take_readouts(mano_deferred_layers_t *layers,
                                        mano_deferred_entries_t *out);

/// Drops the queued popups, keeping their block for the next frame.
void mano_deferred_layers_clear_popups(mano_deferred_layers_t *layers);

/// @return True while at least one popup waits to be drawn.
bool mano_deferred_layers_has_popups(const mano_deferred_layers_t *layers);

/// Frees the block `entries` owns and zeroes it; NULL is a no-op.
void mano_deferred_entries_release(mano_deferred_entries_t *entries);

#endif // MANO_ENGINE_UI_DEFERRED_LAYERS_H
