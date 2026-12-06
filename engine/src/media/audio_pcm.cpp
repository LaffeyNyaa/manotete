#include "mano/engine/media/audio_pcm.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "mano/engine/media/audio.h"

namespace mano::engine::media {

namespace audio_detail {

std::vector<float> resample_stereo(const std::vector<float> &samples, int rate,
                                   int target_rate) {
    if (samples.empty() || rate <= 0 || target_rate <= 0) {
        return samples;
    }

    const std::size_t frames = samples.size() / 2U;

    const std::size_t count = static_cast<std::size_t>(
        static_cast<double>(frames) * static_cast<double>(target_rate) /
        static_cast<double>(rate));

    if (count == 0) {
        return {};
    }

    const double step =
        static_cast<double>(rate) / static_cast<double>(target_rate);

    std::vector<float> out(count * 2U);

    for (std::size_t index = 0; index < count; ++index) {
        const double source = static_cast<double>(index) * step;
        const std::size_t first = static_cast<std::size_t>(source);

        const std::size_t second = first + 1 < frames ? first + 1 : first;

        const double fraction = source - static_cast<double>(first);

        const float weight = static_cast<float>(fraction);

        for (std::size_t channel = 0; channel < 2U; ++channel) {
            const float value =
                samples[first * 2U + channel] * (1.0f - weight) +
                samples[second * 2U + channel] * weight;

            out[index * 2U + channel] = value;
        }
    }

    return out;
}

float gain_from_mean_square(double mean) {
    if (mean <= 0.0) {
        return 1.0f;
    }

    const double rms = std::sqrt(mean);

    return std::clamp(static_cast<float>(audio_reference_rms / rms), 0.30f,
                      16.0f);
}

} // namespace audio_detail

float music_playback_gain(float source_gain, float volume) {
    return source_gain * std::clamp(volume, 0.0f, 1.0f);
}

float loudness_gain(const float *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return 1.0f;
    }

    double sum = 0.0;

    for (std::size_t index = 0; index < count; ++index) {
        const double value = samples[index];
        sum += value * value;
    }

    return audio_detail::gain_from_mean_square(sum /
                                               static_cast<double>(count));
}

clip from_pcm16(const std::int16_t *samples, std::size_t frame_count,
                int sample_rate) {
    if (samples == nullptr || frame_count == 0 || sample_rate <= 0) {
        throw std::runtime_error("invalid pcm16 clip");
    }

    clip result;
    result.samples.resize(frame_count);

    for (std::size_t index = 0; index < frame_count; ++index) {
        result.samples[index] = static_cast<float>(samples[index]) / 32768.0f;
    }

    result.sample_rate = sample_rate;
    return result;
}

void to_pcm16(const float *samples, std::size_t count, std::int16_t *out) {
    if (samples == nullptr || out == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < count; ++index) {
        float value = samples[index];

        if (value > 1.0f) {
            value = 1.0f;
        } else if (value < -1.0f) {
            value = -1.0f;
        }

        out[index] = static_cast<std::int16_t>(value * 32767.0f);
    }
}

std::vector<std::int16_t> to_pcm16(const clip &source) {
    std::vector<std::int16_t> result(source.samples.size());

    to_pcm16(source.samples.data(), source.samples.size(), result.data());

    return result;
}

} // namespace mano::engine::media
