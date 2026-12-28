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
float limit_voice_sample(float value) {
    constexpr float headroom = 1.0F - voice_clip_knee;

    const float magnitude = std::fabs(value);

    if (magnitude > voice_clip_knee) {
        const float sign = value < 0.0F ? -1.0F : 1.0F;
        const float excess = magnitude - voice_clip_knee;

        value = sign *
                (voice_clip_knee + (headroom * std::tanh(excess / headroom)));
    }

    return std::clamp(value, -1.0F, 1.0F);
}

std::size_t measure_span_samples(std::uint32_t sample_rate,
                                 std::uint32_t milliseconds) {
    return static_cast<std::size_t>(sample_rate) * milliseconds / 1000U;
}
} // namespace

bool voice_loudness_lock::locked() const { return locked_; }

float voice_loudness_lock::gain() const { return gain_; }

float voice_loudness_lock::applied_gain() const { return applied_gain_; }

std::size_t voice_loudness_lock::measured() const { return measured_; }

void voice_loudness_lock::set_applied_gain(float value) {
    applied_gain_ = value;
}

double voice_loudness_lock::measured_gain() const {
    const double rms = std::sqrt(sum_squares_ / static_cast<double>(measured_));

    double gain = static_cast<double>(voice_target_rms) / rms;

    gain = std::clamp(gain, static_cast<double>(voice_lock_min_gain),
                      static_cast<double>(voice_lock_max_gain));

    if (peak_ > 0.0 && gain * peak_ > voice_lock_peak_ceiling) {
        gain = static_cast<double>(voice_lock_peak_ceiling) / peak_;
    }

    return gain;
}

void voice_loudness_lock::accumulate_chunk(std::span<const std::int16_t> pcm,
                                           const normalize_params &params) {
    if (locked_) {
        return;
    }

    constexpr double scale = 32767.0;
    double chunk_sum = 0.0;
    double chunk_total = 0.0;
    double chunk_peak = 0.0;

    for (const std::int16_t sample : pcm) {
        const double value = static_cast<double>(sample) / scale;

        chunk_sum += value * value;
        chunk_total += value;
        chunk_peak = std::max(chunk_peak, std::fabs(value));
    }

    const auto count = static_cast<double>(pcm.size());
    const double mean = chunk_total / count;
    const double dc_free_sum = std::max(0.0, chunk_sum - (count * mean * mean));
    const double chunk_rms = std::sqrt(dc_free_sum / count);

    // Silence carries no speech to learn from; counting it would pull the
    // locked gain toward the noise floor and then blare the next onset.
    if (chunk_rms <= voice_gate_rms) {
        return;
    }

    sum_squares_ += dc_free_sum;
    measured_ += pcm.size();
    peak_ = std::max(peak_, chunk_peak);

    const std::size_t needed =
        measure_span_samples(params.sample_rate, voice_lock_measure_ms);

    if (!params.closing && measured_ < needed) {
        return;
    }

    gain_ = static_cast<float>(measured_gain());
    locked_ = true;
}

void voice_loudness_lock::ramp_and_apply(std::span<std::int16_t> pcm,
                                         const normalize_params &params) {
    constexpr float scale = 32767.0F;

    const float target = gain_;

    if (applied_gain_ == target) {
        voice_normalizer::apply_gain(pcm, target);
        return;
    }

    const std::size_t span =
        measure_span_samples(params.sample_rate, voice_gain_ramp_ms);

    const std::size_t ramp = params.closing ? std::min(span, pcm.size()) : span;

    const float step =
        ramp == 0U ? target - applied_gain_
                   : (target - applied_gain_) / static_cast<float>(ramp);

    float gain = applied_gain_;

    for (std::int16_t &sample : pcm) {
        gain =
            std::fabs(target - gain) <= std::fabs(step) ? target : gain + step;

        const float value =
            limit_voice_sample(static_cast<float>(sample) / scale * gain);

        sample = static_cast<std::int16_t>(value * scale);
    }

    applied_gain_ = gain;
}

float voice_loudness_gain(float rms) {
    const double mean = static_cast<double>(rms) * static_cast<double>(rms);
    return gain_from_mean_square(mean);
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
        const float value =
            limit_voice_sample(static_cast<float>(sample) / scale * gain);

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
        value = limit_voice_sample(value * gain);
    }
}

float voice_normalizer::normalize_chunk(voice_loudness_lock &lock,
                                        std::span<std::int16_t> pcm,
                                        std::uint32_t sample_rate,
                                        bool closing) {
    if (pcm.empty() || sample_rate == 0U) {
        return lock.gain();
    }

    lock.accumulate_chunk(
        pcm, normalize_params{.sample_rate = sample_rate, .closing = closing});

    if (!lock.locked()) {
        return lock.gain();
    }

    lock.set_applied_gain(lock.gain());

    voice_normalizer::apply_gain(pcm, lock.gain());

    return lock.gain();
}

void voice_normalizer::apply_chunk(voice_loudness_lock &lock,
                                   std::span<std::int16_t> pcm,
                                   const normalize_params &params) {
    if (pcm.empty() || params.sample_rate == 0U) {
        return;
    }

    lock.accumulate_chunk(pcm, params);

    if (!lock.locked()) {
        return;
    }

    lock.ramp_and_apply(pcm, params);
}

float voice_normalizer::clip_fn::operator()(std::int16_t *samples,
                                            std::size_t count) const {
    return normalize_clip(samples, count);
}

void voice_normalizer::clip_fn::operator()(float *samples,
                                           std::size_t count) const {
    normalize_clip(samples, count);
}
} // namespace manotete::engine::media
