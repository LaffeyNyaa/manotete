#include "manotete/engine/media/wav.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <vector>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t wav_header_size = 44;
constexpr float wav_peak = 32767.0F;

/// The RIFF chunk tags as byte tables: writing them with a range copy keeps
/// string literals out of the header entirely.
constexpr std::array<std::uint8_t, 4> riff_tag = {'R', 'I', 'F', 'F'};

constexpr std::array<std::uint8_t, 4> wave_tag = {'W', 'A', 'V', 'E'};

constexpr std::array<std::uint8_t, 4> fmt_tag = {'f', 'm', 't', ' '};

constexpr std::array<std::uint8_t, 4> data_tag = {'d', 'a', 't', 'a'};

std::uint16_t encode_mono16(float sample) {
    const float value = std::clamp(sample, -1.0F, 1.0F);
    const auto pcm = static_cast<std::int16_t>(value * wav_peak);
    return static_cast<std::uint16_t>(pcm);
}
} // namespace

std::vector<std::uint8_t> wav_encode_mono16(std::span<const float> samples,
                                            int sample_rate) {
    const auto data_size =
        static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));

    const std::uint32_t padded_size = (data_size + 1U) & ~1U;

    std::vector<std::uint8_t> wave(wav_header_size + padded_size, 0);
    const std::span<std::uint8_t> header{wave};

    std::ranges::copy(riff_tag, header.begin());
    core::bytes::put_u32_le(header.subspan(4, 4).data(), 36U + padded_size);
    std::ranges::copy(wave_tag, header.subspan(8).begin());
    std::ranges::copy(fmt_tag, header.subspan(12).begin());
    core::bytes::put_u32_le(header.subspan(16, 4).data(), 16U);
    core::bytes::put_u16_le(header.subspan(20, 2).data(), 1U);
    core::bytes::put_u16_le(header.subspan(22, 2).data(), 1U);

    const auto rate = static_cast<std::uint32_t>(sample_rate);
    core::bytes::put_u32_le(header.subspan(24, 4).data(), rate);
    core::bytes::put_u32_le(header.subspan(28, 4).data(), rate * 2U);
    core::bytes::put_u16_le(header.subspan(32, 2).data(), 2U);
    core::bytes::put_u16_le(header.subspan(34, 2).data(), 16U);
    std::ranges::copy(data_tag, header.subspan(36).begin());
    core::bytes::put_u32_le(header.subspan(40, 4).data(), data_size);

    std::size_t index = 0;

    for (const float sample : samples) {
        const std::size_t slot = wav_header_size + (index * 2U);

        core::bytes::put_u16_le(header.subspan(slot, 2).data(),
                                encode_mono16(sample));

        ++index;
    }

    return wave;
}
} // namespace manotete::engine::media
