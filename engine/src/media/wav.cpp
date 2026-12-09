#include "manotete/engine/media/wav.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::media {

namespace {

constexpr std::size_t wav_header_size = 44;
constexpr float wav_peak = 32767.0f;

std::uint16_t encode_mono16(float sample) {
    const float value = std::clamp(sample, -1.0f, 1.0f);
    const auto pcm = static_cast<std::int16_t>(value * wav_peak);

    return static_cast<std::uint16_t>(pcm);
}

} // namespace

std::vector<std::uint8_t> wav_encode_mono16(std::span<const float> samples,
                                            int sample_rate) {
    const std::uint32_t data_size =
        static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));

    const std::uint32_t padded_size = (data_size + 1U) & ~1U;

    std::vector<std::uint8_t> wave(wav_header_size + padded_size, 0);
    std::uint8_t *header = wave.data();

    std::memcpy(header, "RIFF", 4);
    core::put_u32_le(header + 4, 36U + padded_size);
    std::memcpy(header + 8, "WAVE", 4);
    std::memcpy(header + 12, "fmt ", 4);
    core::put_u32_le(header + 16, 16U);
    core::put_u16_le(header + 20, 1U);
    core::put_u16_le(header + 22, 1U);

    const std::uint32_t rate = static_cast<std::uint32_t>(sample_rate);
    core::put_u32_le(header + 24, rate);
    core::put_u32_le(header + 28, rate * 2U);
    core::put_u16_le(header + 32, 2U);
    core::put_u16_le(header + 34, 16U);
    std::memcpy(header + 36, "data", 4);
    core::put_u32_le(header + 40, data_size);

    for (std::size_t index = 0; index < samples.size(); ++index) {
        core::put_u16_le(header + wav_header_size + index * 2U,
                         encode_mono16(samples[index]));
    }

    return wave;
}

} // namespace manotete::engine::media
