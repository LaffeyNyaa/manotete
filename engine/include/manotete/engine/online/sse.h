#ifndef MANO_ENGINE_ONLINE_SSE_H
#define MANO_ENGINE_ONLINE_SSE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/sse_types.h"

/// Incremental state that turns streamed bytes into complete events. The handle
/// is opaque and owns the partial line and the event being assembled.
typedef struct mano_sse_decoder mano_sse_decoder_t;

/// Creates a decoder that has buffered nothing.
/// @return The new handle, or NULL when it cannot be allocated.
mano_sse_decoder_t *mano_sse_decoder_create(void);

/// Releases `decoder` and its buffers; NULL is a no-op.
void mano_sse_decoder_destroy(mano_sse_decoder_t *decoder);

/// Feeds raw bytes into the decoder and appends every completed event to
/// `out_events`, which accumulates across calls. Once `overflowed` is set the
/// bytes are discarded, so an oversized line is never accumulated.
/// @param decoder Decoder to feed; must not be NULL.
/// @param data Borrowed bytes; NULL is allowed only with a zero `size`.
/// @param out_events Receives the completed events, each owning its two texts;
/// release it with `mano_sse_events_destroy`, which also
/// clears every event it holds. Events already delivered stay valid until then.
/// @return OK, ERR_INVALID for a NULL decoder or out parameter or a NULL `data`
/// with a non-zero `size`, or ERR_ALLOC when a buffer or the run cannot grow.
mano_status_t mano_sse_decoder_feed(mano_sse_decoder_t *decoder,
                                    const char *data, size_t size,
                                    mano_sse_events_t *out_events);

/// @return True once a line or event payload exceeded
/// `MANO_SSE_LINE_LIMIT_BYTES` or
/// `MANO_SSE_DATA_LIMIT_BYTES`; the decoder then buffers
/// nothing more and its caller must treat the stream as failed.
bool mano_sse_decoder_overflowed(const mano_sse_decoder_t *decoder);

/// Releases the two texts of `event` and zeroes it; NULL is a no-op.
void mano_sse_event_destroy(mano_sse_event_t *event);

/// Releases every event of `events` and then the run itself, zeroing it; NULL
/// is a no-op.
void mano_sse_events_destroy(mano_sse_events_t *events);

#endif // MANO_ENGINE_ONLINE_SSE_H
