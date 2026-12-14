#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H

#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/media/audio_music.h"

namespace manotete::engine::media::audio_detail {
/** Decodes `path` to mono samples, forcing `target_rate` when positive. */
std::vector<float> decode_mp3(const std::string &path, int target_rate,
                              int *out_rate);

/** Fills `stream` from `path` on the calling thread until the track ends,
    loops, or another thread cancels it. */
void stream_ogg_music(const std::shared_ptr<music_ring> &stream,
                      const std::string &path);
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_CODEC_H
