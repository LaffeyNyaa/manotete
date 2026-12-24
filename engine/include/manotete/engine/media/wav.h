#ifndef MANOTETE_ENGINE_MEDIA_WAV_H
#define MANOTETE_ENGINE_MEDIA_WAV_H

#include <cstdint>
#include <span>
#include <vector>

namespace manotete::engine::media {
/// @param sample_rate Sample rate recorded in the WAV header.
/// @return 44-byte header followed by clipped 16-bit mono samples.
/// @throws std::bad_alloc when a container or string grows.
std::vector<std::uint8_t> wav_encode_mono16(std::span<const float> samples,
                                            int sample_rate);
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_WAV_H
