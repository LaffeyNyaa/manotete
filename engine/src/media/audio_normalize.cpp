#include "manotete/engine/media/audio_normalize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_pcm.h"

namespace manotete::engine::media {
namespace {
struct normalize_helpers {
    /// The int16 and float voice normalizers share this so their loudness rules
    /// cannot drift apart.
    static float limit_voice_sample(float value) {
        constexpr float headroom = 1.0F - voice_clip_knee;

        const float magnitude = std::fabs(value);

        if (magnitude > voice_clip_knee) {
            const float sign = value < 0.0F ? -1.0F : 1.0F;
            const float excess = magnitude - voice_clip_knee;

            value = sign * (voice_clip_knee +
                            (headroom * std::tanh(excess / headroom)));
        }

        return std::clamp(value, -1.0F, 1.0F);
    }

    /// Samples of `milliseconds` at `sample_rate`, the shortest stretch whose
    /// RMS represents the utterance rather than one consonant blip.
    static std::size_t measure_span_samples(std::uint32_t sample_rate,
                                            std::uint32_t milliseconds) {
        return static_cast<std::size_t>(sample_rate) * milliseconds / 1000U;
    }

    /// Turns the accumulated measurement into the utterance's one gain: target
    /// over RMS, limited, then lowered so the measured peak stays under the
    /// ceiling, because a locked gain cannot react to a later louder onset by
    /// itself.
    static double lock_measured_gain(const voice_loudness_lock &state) {
        const double rms =
            std::sqrt(state.sum_squares / static_cast<double>(state.measured));

        double gain = static_cast<double>(voice_target_rms) / rms;

        gain = std::clamp(gain, static_cast<double>(voice_lock_min_gain),
                          static_cast<double>(voice_lock_max_gain));

        if (state.peak > 0.0 && gain * state.peak > voice_lock_peak_ceiling) {
            gain = static_cast<double>(voice_lock_peak_ceiling) / state.peak;
        }

        return gain;
    }
};
} // namespace

float voice_loudness_gain(float rms) {
    const double mean = static_cast<double>(rms) * static_cast<double>(rms);
    return audio_detail::gain_from_mean_square(mean);
}

float pcm16_rms(const std::int16_t *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return 0.0F;
    }

    constexpr float scale = 32767.0F;
    const std::span<const std::int16_t> view{samples, count};
    double sum_squares = 0.0;

    for (const std::int16_t sample : view) {
        const float value = static_cast<float>(sample) / scale;
        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(
        static_cast<float>(sum_squares / static_cast<double>(count)));
}

void voice_normalizer::apply_gain(std::span<std::int16_t> samples, float gain) {
    constexpr float scale = 32767.0F;

    for (std::int16_t &sample : samples) {
        const float value = normalize_helpers::limit_voice_sample(
            static_cast<float>(sample) / scale * gain);

        sample = static_cast<std::int16_t>(value * scale);
    }
}

float voice_normalizer::normalize_clip(std::int16_t *samples,
                                       std::size_t count) {
    const float rms = pcm16_rms(samples, count);

    if (rms <= voice_gate_rms) {
        return 1.0F;
    }

    const float gain = voice_loudness_gain(rms);
    voice_normalizer::apply_gain({samples, count}, gain);
    return gain;
}

void voice_normalizer::normalize_clip(float *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return;
    }

    double sum_squares = 0.0;
    const std::span<float> view{samples, count};

    for (const float value : view) {
        sum_squares += static_cast<double>(value) * value;
    }

    const float rms =
        std::sqrt(static_cast<float>(sum_squares / static_cast<double>(count)));

    if (rms <= voice_gate_rms) {
        return;
    }

    const float gain = voice_loudness_gain(rms);

    for (float &value : view) {
        value = normalize_helpers::limit_voice_sample(value * gain);
    }
}

float voice_normalizer::normalize_chunk(voice_loudness_lock &lock,
                                        std::span<std::int16_t> pcm,
                                        std::uint32_t sample_rate,
                                        bool closing) {
    if (pcm.empty() || sample_rate == 0U) {
        return lock.gain;
    }

    if (lock.locked) {
        voice_normalizer::apply_gain(pcm, lock.gain);
        return lock.gain;
    }

    constexpr double scale = 32767.0;
    double chunk_sum = 0.0;
    double chunk_peak = 0.0;

    for (const std::int16_t sample : pcm) {
        const double value = static_cast<double>(sample) / scale;
        chunk_sum += value * value;
        chunk_peak = std::max(chunk_peak, std::fabs(value));
    }

    const double chunk_rms =
        std::sqrt(chunk_sum / static_cast<double>(pcm.size()));

    // Silence carries no speech to learn from; counting it would pull the
    // locked gain toward the noise floor and then blare the next onset.
    if (chunk_rms <= voice_gate_rms) {
        return lock.gain;
    }

    lock.sum_squares += chunk_sum;
    lock.measured += pcm.size();
    lock.peak = std::max(lock.peak, chunk_peak);

    const std::size_t needed = normalize_helpers::measure_span_samples(
        sample_rate, voice_lock_measure_ms);

    if (!closing && lock.measured < needed) {
        return lock.gain;
    }

    lock.gain = static_cast<float>(normalize_helpers::lock_measured_gain(lock));

    lock.locked = true;

    voice_normalizer::apply_gain(pcm, lock.gain);
    return lock.gain;
}
} // namespace manotete::engine::media
