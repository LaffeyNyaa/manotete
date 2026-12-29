#ifndef MANO_ENGINE_ONLINE_SSE_TYPES_H
#define MANO_ENGINE_ONLINE_SSE_TYPES_H

#include <stddef.h>

/// Longest single SSE line the decoder buffers. A real event is a short JSON
/// envelope or one base64 audio chunk per line, far under 256 KiB; anything
/// longer means a provider sent an unterminated line, so the decoder stops
/// instead of buffering the rest of the stream.
#define MANO_SSE_LINE_LIMIT_BYTES (256U * 1024U)

/// Longest `data:` payload of one event the decoder assembles across its lines.
/// 1 MiB is the practical upper bound of one base64-encoded audio event, so a
/// larger accumulation can only be a broken or hostile stream.
#define MANO_SSE_DATA_LIMIT_BYTES (1024U * 1024U)

/// One complete server-sent event. Both texts are owned by the event and
/// released when it is cleared with `mano_sse_event_destroy`.
typedef struct mano_sse_event {
    /// Event name from the `event:` field; empty when the stream sent none.
    char *event;

    /// Joined `data:` payload, with one line break between the lines; empty
    /// when the stream sent none.
    char *data;
} mano_sse_event_t;

/// A growable run of completed events, reused across feeds so one stream does
/// not reallocate per chunk. `items` is allocated by the callee and released by
/// the caller with `mano_sse_events_destroy`.
typedef struct mano_sse_events {
    mano_sse_event_t *items;
    size_t count;
    size_t capacity;
} mano_sse_events_t;

#endif // MANO_ENGINE_ONLINE_SSE_TYPES_H
