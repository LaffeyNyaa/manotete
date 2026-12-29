#ifndef MANO_ENGINE_MEDIA_AUDIO_CODEC_H
#define MANO_ENGINE_MEDIA_AUDIO_CODEC_H

#include <stddef.h>

#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_result_types.h"

/// Decodes an MP3 file to mono samples, resampling to `target_rate` when it is
/// positive.
/// @param path Borrowed file path.
/// @param target_rate Target rate, or zero to keep the native rate.
/// @return The mono clip on success; its rate is the rate of the returned
/// samples and the caller owns `value`.
mano_clip_result_t mano_audio_codec_decode_mp3(const char *path,
                                               size_t path_size,
                                               int target_rate);

/// Decodes any supported music file (OGG or MP3) to interleaved stereo at
/// `sample_rate`, or the native rate when `sample_rate` is not positive.
/// @return The stereo clip on success, ERR_UNSUPPORTED for any other
/// container, or the decoder's status.
mano_stereo_clip_result_t mano_audio_codec_decode_music_stereo(const char *path,
                                                               size_t path_size,
                                                               int sample_rate);

/// Fills `ring` from an MP3 file on the calling thread until the track ends,
/// loops, or another thread cancels it.
void mano_audio_codec_stream_mp3_music(mano_music_ring_t *ring,
                                       const char *path, size_t path_size);

/// Fills `ring` from an OGG file on the calling thread until the track ends,
/// loops, or another thread cancels it.
void mano_audio_codec_stream_ogg_music(mano_music_ring_t *ring,
                                       const char *path, size_t path_size);

#endif // MANO_ENGINE_MEDIA_AUDIO_CODEC_H
