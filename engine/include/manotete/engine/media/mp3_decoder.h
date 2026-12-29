#ifndef MANO_ENGINE_MEDIA_MP3_DECODER_H
#define MANO_ENGINE_MEDIA_MP3_DECODER_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Interleaved left/right floats and the rate those samples were decoded at.
typedef struct mano_mp3_frames {
    float *samples;
    size_t frame_count;
    int rate;
} mano_mp3_frames_t;

/// Decodes a whole MP3 file into interleaved stereo frames. Reads through the
/// platform file layer, which handles non-ASCII paths on Windows, and hands
/// the bytes to dr_mp3 in memory. Mono frames mirror their sample into both
/// channels, so the stored layout is always interleaved stereo.
/// @param path Borrowed file path.
/// @param out Receives the interleaved stereo block on success; the block is
/// allocated with `malloc` and released with `free`. On failure `samples` is
/// NULL and `frame_count` and `rate` are zero.
/// @return OK, ERR_INVALID for an empty path or NULL `out`, the read's status,
/// ERR_PARSE when the file is not a readable MP3, ERR_ALLOC, or ERR_RANGE.
mano_status_t mano_mp3_decoder_decode_frames(const char *path, size_t path_size,
                                             mano_mp3_frames_t *out);

#endif // MANO_ENGINE_MEDIA_MP3_DECODER_H
