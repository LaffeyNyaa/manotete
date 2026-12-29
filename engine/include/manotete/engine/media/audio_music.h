#ifndef MANO_ENGINE_MEDIA_AUDIO_MUSIC_H
#define MANO_ENGINE_MEDIA_AUDIO_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Capacity in stereo frames of one decoded music ring.
#define MANO_MUSIC_RING_FRAMES 65536U

/// Decoded music shared by its decode thread and the mix callback; the atomics
/// are the only synchronisation between the two. The handle is opaque and
/// reference-counted, because the decode worker and the player each keep it
/// alive.
typedef struct mano_music_ring mano_music_ring_t;

/// Creates a zeroed ring holding `frame_capacity` stereo frames with one
/// reference.
/// @return The new handle, or NULL when it cannot be allocated.
mano_music_ring_t *mano_music_ring_create(size_t frame_capacity);

/// Adds one reference; NULL is a no-op.
void mano_music_ring_retain(mano_music_ring_t *ring);

/// Drops one reference and frees the ring when the last one goes; NULL is a
/// no-op.
void mano_music_ring_release(mano_music_ring_t *ring);

/// @return Ring capacity in stereo frames, or 0 for NULL.
size_t mano_music_ring_capacity(const mano_music_ring_t *ring);

void mano_music_ring_set_sample_rate(mano_music_ring_t *ring, int rate);
int mano_music_ring_sample_rate(const mano_music_ring_t *ring);

void mano_music_ring_set_loop(mano_music_ring_t *ring, bool loop);
bool mano_music_ring_loop(const mano_music_ring_t *ring);

void mano_music_ring_set_cancel(mano_music_ring_t *ring, bool cancel);
bool mano_music_ring_cancel(const mano_music_ring_t *ring);

void mano_music_ring_set_ended(mano_music_ring_t *ring, bool ended);
bool mano_music_ring_ended(const mano_music_ring_t *ring);

void mano_music_ring_set_failed(mano_music_ring_t *ring, bool failed);
bool mano_music_ring_failed(const mano_music_ring_t *ring);

uint64_t mano_music_ring_read(const mano_music_ring_t *ring);
void mano_music_ring_set_read(mano_music_ring_t *ring, uint64_t position);

uint64_t mano_music_ring_write_position(const mano_music_ring_t *ring);
void mano_music_ring_set_write(mano_music_ring_t *ring, uint64_t position);

/// @return The sample of `channel` (0 left, 1 right) at `frame_index`,
/// wrapping through the ring, or 0 for an invalid request.
float mano_music_ring_sample(const mano_music_ring_t *ring,
                             uint64_t frame_index, size_t channel);

/// Writes interleaved stereo frames into `ring`, waiting while the ring is
/// full and stopping when the stream is cancelled; returns the advanced write
/// cursor.
uint64_t mano_music_ring_write(mano_music_ring_t *ring,
                               const float *interleaved, size_t frame_count,
                               uint64_t write);

/// Marks the ring as ended so the mixer stops waiting for more samples.
void mano_music_ring_end(mano_music_ring_t *ring);

/// Marks the ring as failed and ended, so the mixer reports a decode failure
/// instead of waiting for samples that never arrive.
void mano_music_ring_fail(mano_music_ring_t *ring);

#endif // MANO_ENGINE_MEDIA_AUDIO_MUSIC_H
