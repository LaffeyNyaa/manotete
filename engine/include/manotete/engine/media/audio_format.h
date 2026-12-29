#ifndef MANO_ENGINE_MEDIA_AUDIO_FORMAT_H
#define MANO_ENGINE_MEDIA_AUDIO_FORMAT_H

#include <stddef.h>

/// The container a decoder must use, because Android content URIs usually drop
/// the file extension the old name-based choice relied on.
typedef enum mano_audio_format {
    MANO_AUDIO_FORMAT_UNKNOWN = 0,
    MANO_AUDIO_FORMAT_WAV,
    MANO_AUDIO_FORMAT_MP3,
    MANO_AUDIO_FORMAT_OGG
} mano_audio_format_t;

/// Sniffs the container from the first bytes, so Android content URIs that
/// carry no file extension still decode; falls back to the extension when the
/// prefix cannot be read.
/// @param path Borrowed file path.
/// @return The detected container, or
/// `MANO_AUDIO_FORMAT_UNKNOWN`.
mano_audio_format_t mano_audio_format_probe_detect(const char *path,
                                                   size_t path_size);

#endif // MANO_ENGINE_MEDIA_AUDIO_FORMAT_H
