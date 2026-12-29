#ifndef MANO_ENGINE_MEDIA_OGG_READER_H
#define MANO_ENGINE_MEDIA_OGG_READER_H

#include <stddef.h>

#include "manotete/engine/media/audio_result_types.h"

/// Decodes an OGG file block by block through the memory-backed stream, so the
/// buffer-everything decoder, the loudness scan and the music streamer all read
/// a file the same way.
/// @param path Borrowed file path.
/// @param sample_rate Target rate, or zero or negative to keep the native rate.
/// @return The interleaved stereo clip on success; the caller owns `value`.
mano_stereo_clip_result_t mano_ogg_reader_decode_stereo(const char *path,
                                                        size_t path_size,
                                                        int sample_rate);

/// Sums the squared samples of the whole file without buffering them, so a
/// long track can be normalized without decoding it twice.
/// @param path Borrowed file path.
/// @return The normalized gain on success.
mano_audio_float_result_t mano_ogg_reader_loudness_gain(const char *path,
                                                        size_t path_size);

#endif // MANO_ENGINE_MEDIA_OGG_READER_H
