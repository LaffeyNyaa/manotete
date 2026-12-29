#ifndef MANO_ENGINE_MEDIA_OGG_STREAM_H
#define MANO_ENGINE_MEDIA_OGG_STREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// Owns one decoded OGG file so the open, format lookup and close cannot drift
/// apart between the length query and the two decoders. The handle is opaque
/// and keeps the whole file in memory.
typedef struct mano_ogg_stream mano_ogg_stream_t;

/// Reads `path` and opens it as an OGG Vorbis stream.
/// @param path Borrowed file path.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_ogg_stream_destroy`.
/// @return OK, ERR_INVALID for an empty path or NULL `out`, the read's status,
/// ERR_ALLOC, or ERR_PARSE when the bytes are not an OGG Vorbis stream.
mano_status_t mano_ogg_stream_open(const char *path, size_t path_size,
                                   mano_ogg_stream_t **out);

/// Releases `stream`; NULL is a no-op.
void mano_ogg_stream_destroy(mano_ogg_stream_t *stream);

/// @return Channel count of the first logical stream, or 0 for NULL or a file
/// that holds none.
int mano_ogg_stream_channels(const mano_ogg_stream_t *stream);

/// @return Sample rate of the first logical stream, or 0 for NULL or a file
/// that holds none.
int mano_ogg_stream_sample_rate(const mano_ogg_stream_t *stream);

/// @return Length of the first logical stream in PCM frames, or -1 when
/// unknown or for NULL.
int64_t mano_ogg_stream_frame_count(mano_ogg_stream_t *stream);

/// Decodes up to `frames` frames and hands back the library's channel planes,
/// which stay valid until the next read or destroy.
/// @param planes Receives a borrowed array of channel planes; NULL on error.
/// @return Frames decoded, 0 at the end of the stream, or -1 on failure.
long mano_ogg_stream_read(mano_ogg_stream_t *stream, float ***planes,
                          int frames);

/// @return True when the stream rewound to its first frame.
bool mano_ogg_stream_rewind(mano_ogg_stream_t *stream);

#endif // MANO_ENGINE_MEDIA_OGG_STREAM_H
