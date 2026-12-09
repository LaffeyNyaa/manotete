#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace manotete::engine::media {

/** Encodes mono samples as the 16-bit WAV the inference ABI takes: clip to
    [-1, 1], scale by 32767 and truncate, behind a canonical 44-byte header. */
std::vector<std::uint8_t> wav_encode_mono16(std::span<const float> samples,
                                            int sample_rate);

} // namespace manotete::engine::media
