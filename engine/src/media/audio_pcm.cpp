#include "manotete/engine/media/audio_pcm.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"

namespace manotete::engine::media {
namespace audio_detail {
std::vector<float> resample_interleaved(const std::vector<float> &samples,
                                        std::size_t channels, int rate,
                                        int target_rate) {
    if (samples.empty() || channels == 0U || rate <= 0 || target_rate <= 0) {
        return samples;
    }

    const std::size_t frames = samples.size() / channels;

    const auto count = static_cast<std::size_t>(
        static_cast<double>(frames) * static_cast<double>(target_rate) /
        static_cast<double>(rate));

    if (count == 0) {
        return {};
    }

    const double step =
        static_cast<double>(rate) / static_cast<double>(target_rate);

    std::vector<float> out(count * channels);

    for (std::size_t index = 0; index < count; ++index) {
        const double source = static_cast<double>(index) * step;
        const auto first = static_cast<std::size_t>(source);

        const std::size_t second = first + 1 < frames ? first + 1 : first;

        const double fraction = source - static_cast<double>(first);

        for (std::size_t channel = 0; channel < channels; ++channel) {
            const double before = samples.at((first * channels) + channel);
            const double after = samples.at((second * channels) + channel);

            out.at((index * channels) + channel) = static_cast<float>(
                (before * (1.0 - fraction)) + (after * fraction));
        }
    }

    return out;
}

std::vector<float> downmix_stereo(const std::vector<float> &samples) {
    const std::size_t frames = samples.size() / 2U;

    std::vector<float> out(frames);

    for (std::size_t index = 0; index < frames; ++index) {
        out.at(index) =
            (samples.at(index * 2U) + samples.at((index * 2U) + 1U)) * 0.5F;
    }

    return out;
}

float gain_from_mean_square(double mean) {
    if (mean <= 0.0) {
        return 1.0F;
    }

    const double rms = std::sqrt(mean);

    return std::clamp(static_cast<float>(audio_reference_rms / rms),
                      voice_min_gain, voice_max_gain);
}
} // namespace audio_detail

float music_playback_gain(float source_gain, float volume) {
    return source_gain * std::clamp(volume, 0.0F, 1.0F);
}

float loudness_gain(const float *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return 1.0F;
    }

    double sum = 0.0;
    const std::span<const float> input{samples, count};

    for (const float value : input) {
        sum += value * value;
    }

    return audio_detail::gain_from_mean_square(sum /
                                               static_cast<double>(count));
}

clip audio::from_pcm16(const std::int16_t *samples, std::size_t frame_count,
                       int sample_rate) {
    if (samples == nullptr || frame_count == 0 || sample_rate <= 0) {
        throw std::runtime_error("invalid pcm16 clip");
    }

    clip result;
    result.samples.resize(frame_count);

    const std::span<const std::int16_t> input{samples, frame_count};

    std::ranges::transform(input, result.samples.begin(),
                           [](std::int16_t value) {
                               return static_cast<float>(value) / 32768.0F;
                           });

    result.sample_rate = sample_rate;
    return result;
}

void audio::to_pcm16(const float *samples, std::size_t count,
                     std::int16_t *out) {
    if (samples == nullptr || out == nullptr) {
        return;
    }

    const std::span<const float> input{samples, count};
    const std::span<std::int16_t> output{out, count};

    std::ranges::transform(input, output.begin(), [](float value) {
        const float clamped = std::clamp(value, -1.0F, 1.0F);
        return static_cast<std::int16_t>(clamped * 32767.0F);
    });
}

std::vector<std::int16_t> audio::to_pcm16(const clip &source) {
    std::vector<std::int16_t> result(source.samples.size());
    to_pcm16(source.samples.data(), source.samples.size(), result.data());
    return result;
}
} // namespace manotete::engine::media
