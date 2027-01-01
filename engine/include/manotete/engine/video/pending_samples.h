#ifndef MANO_ENGINE_VIDEO_PENDING_SAMPLES_H
#define MANO_ENGINE_VIDEO_PENDING_SAMPLES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

#if defined(__ANDROID__)

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

/// Holds encoded packets until the muxer knows every track it will receive,
/// because MediaCodec hands out output before the second track has appeared.
/// The handle is opaque; each held packet owns its copied bytes and releases
/// them when flushed or destroyed.
typedef struct mano_pending_samples mano_pending_samples_t;

/// The muxer track indexes a sample set belongs to; a track that never
/// appeared stays negative so its packets are dropped rather than misfiled.
typedef struct {
    int video;
    int audio;
} mano_pending_tracks_t;

/// @return A new empty buffer, or NULL when it cannot be allocated.
mano_pending_samples_t *mano_pending_samples_create(void);

/// Releases every held packet and the handle; NULL is a no-op.
void mano_pending_samples_destroy(mano_pending_samples_t *samples);

/// Sets the maximum number of packet bytes the buffer may hold.
void mano_pending_samples_set_limit(mano_pending_samples_t *samples,
                                    size_t limit);

/// Copies one encoded packet into the buffer.
/// @return OK, ERR_RANGE when the packet would pass the byte limit,
/// ERR_INVALID when the packet is malformed, or ERR_ALLOC when the copy
/// cannot be allocated.
mano_status_t mano_pending_samples_append(mano_pending_samples_t *samples,
                                          bool video,
                                          const AMediaCodecBufferInfo *info,
                                          const uint8_t *data);

/// Writes the held packets in order to `muxer`, skipping tracks that never
/// appeared. The buffer is emptied only when every packet was written.
/// @return OK, or ERR_IO when the muxer rejects one packet.
mano_status_t mano_pending_samples_flush(mano_pending_samples_t *samples,
                                         AMediaMuxer *muxer,
                                         mano_pending_tracks_t tracks);

#endif // defined(__ANDROID__)

#endif // MANO_ENGINE_VIDEO_PENDING_SAMPLES_H
