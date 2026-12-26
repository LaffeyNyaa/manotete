#ifndef MANOTETE_ENGINE_MEDIA_OGG_READER_H
#define MANOTETE_ENGINE_MEDIA_OGG_READER_H

#include <string>

#include "manotete/engine/media/stereo_clip.h"

namespace manotete::engine::media::detail {
/// The reading half of the OGG codec: it decodes one file block by block
/// through the memory-backed stream, so the buffer-everything decoder, the
/// loudness scan and the music streamer all read a file the same way.
class ogg_reader {
  public:
    /// Decodes `path` to interleaved stereo at `sample_rate`, or at the file's
    /// native rate when the target is not positive.
    /// @throws std::runtime_error when the file cannot be opened or decoded.
    /// @throws std::bad_alloc when a container or string grows.
    static stereo_clip decode_stereo(const std::string &path, int sample_rate);

    /// Sums the squared samples of the whole file without buffering them, so a
    /// long track can be normalized without decoding it twice.
    /// @throws std::runtime_error when the file cannot be opened or decoded.
    static float loudness_gain(const std::string &path);
};
} // namespace manotete::engine::media::detail

#endif // MANOTETE_ENGINE_MEDIA_OGG_READER_H
