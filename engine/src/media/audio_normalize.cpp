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
/// The int16 and float voice normalizers share this so their loudness rules
/// cannot drift apart.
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

/// Samples of `milliseconds` at `sample_rate`, the shortest stretch whose
/// RMS represents the utterance rather than one consonant blip.
std::size_t measure_span_samples(std::uint32_t sample_rate,
                                 std::uint32_t milliseconds) {
    return static_cast<std::size_t>(sample_rate) * milliseconds / 1000U;
}

/// Turns the accumulated measurement into the utterance's one gain: target
/// over RMS, limited, then lowered so the measured peak stays under the
/// ceiling, because a locked gain cannot react to a later louder onset by
/// itself.
double lock_measured_gain(const voice_loudness_lock &state) {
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

/// Adds one chunk's loudness to `lock`, ignoring its DC. A decoder that leaves
/// a 0.03 offset on silent audio otherwise measured above voice_gate_rms and
/// taught the lock a gain from no speech at all. Subtracting the square of the
/// block mean is exactly the DC-free energy and needs no filter state to carry
/// across chunks; a one-pole high-pass would instead ring a plosive onset past
/// its own peak, and the peak ceiling would then under-drive the whole
/// utterance. The stored peak stays the raw one, because that is what the
/// output is clipped against.
void accumulate_chunk(voice_loudness_lock &lock,
                      std::span<const std::int16_t> pcm,
                      const normalize_params &params) {
    if (lock.locked) {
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

    lock.sum_squares += dc_free_sum;
    lock.measured += pcm.size();
    lock.peak = std::max(lock.peak, chunk_peak);

    const std::size_t needed =
        measure_span_samples(params.sample_rate, voice_lock_measure_ms);

    if (!params.closing && lock.measured < needed) {
        return;
    }

    lock.gain = static_cast<float>(lock_measured_gain(lock));
    lock.locked = true;
}

/// Walks every sample's gain toward `lock.gain` by one ramp-length's worth of
/// the remaining distance, so a chunk shorter than voice_gain_ramp_ms carries
/// the walk on into the next chunk instead of finishing it early and stepping
/// again. The applied gain lives in the lock, which is why consecutive chunks
/// of one utterance sound as one glide. A closing chunk shortens its own ramp
/// to its sample count: letting the tail keep gliding would leave the last
/// block short of the locked gain, and a whole utterance that is one closing
/// block would never smooth at all.
void ramp_and_apply(voice_loudness_lock &lock, std::span<std::int16_t> pcm,
                    const normalize_params &params) {
    constexpr float scale = 32767.0F;

    const float target = lock.gain;

    if (lock.applied_gain == target) {
        voice_normalizer::apply_gain(pcm, target);
        return;
    }

    const std::size_t span =
        measure_span_samples(params.sample_rate, voice_gain_ramp_ms);

    const std::size_t ramp = params.closing ? std::min(span, pcm.size()) : span;

    const float step =
        ramp == 0U ? target - lock.applied_gain
                   : (target - lock.applied_gain) / static_cast<float>(ramp);

    float gain = lock.applied_gain;

    for (std::int16_t &sample : pcm) {
        gain =
            std::fabs(target - gain) <= std::fabs(step) ? target : gain + step;

        const float value =
            limit_voice_sample(static_cast<float>(sample) / scale * gain);

        sample = static_cast<std::int16_t>(value * scale);
    }

    lock.applied_gain = gain;
}
} // namespace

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
        return lock.gain;
    }

    accumulate_chunk(
        lock, pcm,
        normalize_params{.sample_rate = sample_rate, .closing = closing});

    if (!lock.locked) {
        return lock.gain;
    }

    lock.applied_gain = lock.gain;

    voice_normalizer::apply_gain(pcm, lock.gain);

    return lock.gain;
}

void voice_normalizer::apply_chunk(voice_loudness_lock &lock,
                                   std::span<std::int16_t> pcm,
                                   const normalize_params &params) {
    if (pcm.empty() || params.sample_rate == 0U) {
        return;
    }

    accumulate_chunk(lock, pcm, params);

    if (!lock.locked) {
        return;
    }

    ramp_and_apply(lock, pcm, params);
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
