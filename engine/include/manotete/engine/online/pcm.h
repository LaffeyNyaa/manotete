#ifndef MANO_ENGINE_ONLINE_PCM_H
#define MANO_ENGINE_ONLINE_PCM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// One block of decoded PCM samples, reused across feeds so a stream does not
/// reallocate per chunk. `items` is allocated by the callee and released by the
/// caller with `mano_pcm16_samples_destroy`.
typedef struct mano_pcm16_samples {
    int16_t *items;
    size_t count;
    size_t capacity;
} mano_pcm16_samples_t;

/// Receives one chunk of decoded PCM samples as they arrive. `samples` is
/// borrowed and stays valid only for the call; `user` is the context passed to
/// the stream call unchanged.
typedef void (*mano_pcm_chunk_fn_t)(const int16_t *samples, size_t sample_count,
                                    uint32_t sample_rate, void *user);

/// Decodes signed little-endian PCM16, preserving samples across arbitrary
/// network chunk boundaries: a chunk ending on the low byte of a sample keeps
/// it for the next feed. The handle is opaque and owns the pending low byte.
typedef struct mano_pcm16_state mano_pcm16_state_t;

/// Creates a decoder holding no pending byte.
/// @return The new handle, or NULL when it cannot be allocated.
mano_pcm16_state_t *mano_pcm16_state_create(void);

/// Releases `state`; NULL is a no-op.
void mano_pcm16_state_destroy(mano_pcm16_state_t *state);

/// Decodes the samples `data` completes, joining the pending low byte of a
/// previous chunk to the first byte when one is held.
/// @param state Decoder to feed; must not be NULL.
/// @param data Borrowed bytes; NULL is allowed only with a zero `size`.
/// @param out_samples Receives this call's samples, replacing its contents and
/// keeping the block for the next call.
/// @return OK, ERR_INVALID for a NULL state or out parameter or a NULL `data`
/// with a non-zero `size`, or ERR_ALLOC when the block cannot grow.
mano_status_t mano_pcm16_state_feed(mano_pcm16_state_t *state,
                                    const uint8_t *data, size_t size,
                                    mano_pcm16_samples_t *out_samples);

/// Releases the block of `samples` and zeroes it; NULL is a no-op.
void mano_pcm16_samples_destroy(mano_pcm16_samples_t *samples);

/// @return True while the low byte of a split sample waits for its high byte.
bool mano_pcm16_state_has_pending(const mano_pcm16_state_t *state);

#endif // MANO_ENGINE_ONLINE_PCM_H
