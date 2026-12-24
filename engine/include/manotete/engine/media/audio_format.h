#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_FORMAT_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_FORMAT_H

#include <cstdint>
#include <string>

namespace manotete::engine::media {
/// The container a decoder must use, because Android content URIs usually drop
/// the file extension the old name-based choice relied on.
enum class audio_format : std::uint8_t { Unknown = 0, Wav, Mp3, Ogg };

/// Sniffs the container from the first bytes, so Android content URIs that
/// carry no file extension still decode.
class audio_format_probe {
  public:
    /// Sniffs the container from the first bytes.
    /// @throws std::bad_alloc when a container or string grows.
    static audio_format detect(const std::string &path);
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_FORMAT_H
