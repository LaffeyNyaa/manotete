#include "manotete/engine/media/wav_decoder.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <vector>

#include <SDL3/SDL.h>

namespace manotete::engine::media::detail {
namespace {
/// SDL hands decoded PCM out as untyped bytes, so this is the one seam that
/// re-ties the buffer to the sample type the spec advertises.
template <typename sample_type>
const sample_type *pcm_view(const std::uint8_t *bytes) {
    return std::bit_cast<const sample_type *>(
        std::bit_cast<std::uintptr_t>(bytes));
}

/// Averages every channel of each frame into one mono sample; `normalize` lifts
/// one raw sample into the float range the frame is summed in.
template <typename sample_type, typename normalize_fn>
std::vector<float> downmix_wav(const std::uint8_t *data, std::size_t size,
                               std::size_t channel_count,
                               normalize_fn normalize) {
    const std::size_t frames = size / (sizeof(sample_type) * channel_count);

    std::vector<float> samples(frames);

    const std::span<const sample_type> source{
        pcm_view<sample_type>(data),
        frames * channel_count,
    };

    for (std::size_t frame = 0; frame < frames; ++frame) {
        float value = 0.0F;

        for (const sample_type cell :
             source.subspan(frame * channel_count, channel_count)) {
            value += normalize(cell);
        }

        samples.at(frame) = value / static_cast<float>(channel_count);
    }

    return samples;
}
} // namespace

void wav_decoder::wav_buffer_closer::operator()(std::uint8_t *buffer) const {
    SDL_free(buffer);
}

std::vector<float> wav_decoder::decode(const void *data, std::size_t size,
                                       int *out_rate) {
    const std::unique_ptr<SDL_IOStream, core::detail::io_stream_closer> io(
        SDL_IOFromConstMem(data, static_cast<int>(size)));

    if (io == nullptr) {
        throw std::runtime_error("cannot open wav data");
    }

    SDL_AudioSpec spec;
    std::uint8_t *decoded = nullptr;
    std::uint32_t wav_size = 0;

    const bool loaded =
        SDL_LoadWAV_IO(io.get(), false, &spec, &decoded, &wav_size);

    if (!loaded) {
        throw std::runtime_error("cannot decode wav data");
    }

    const std::unique_ptr<std::uint8_t, wav_buffer_closer> wav_data(decoded);

    if (spec.channels <= 0 || spec.freq <= 0) {
        throw std::runtime_error("unsupported wav format");
    }

    std::vector<float> samples;
    const auto channel_count = static_cast<std::size_t>(spec.channels);

    if (spec.format == SDL_AUDIO_F32) {
        samples = downmix_wav<float>(wav_data.get(), wav_size, channel_count,
                                     [](float cell) { return cell; });
    } else if (spec.format == SDL_AUDIO_S16) {
        samples = downmix_wav<std::int16_t>(
            wav_data.get(), wav_size, channel_count, [](std::int16_t cell) {
                return static_cast<float>(cell) / 32768.0F;
            });
    } else if (spec.format == SDL_AUDIO_U8) {
        samples = downmix_wav<std::uint8_t>(
            wav_data.get(), wav_size, channel_count, [](std::uint8_t cell) {
                return (static_cast<float>(cell) - 128.0F) / 128.0F;
            });
    }

    if (samples.empty()) {
        throw std::runtime_error("unsupported wav format");
    }

    *out_rate = spec.freq;
    return samples;
}
} // namespace manotete::engine::media::detail
