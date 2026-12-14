#include "manotete/engine/media/audio_normalize.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/engine/media/audio.h"

namespace manotete::engine::media {
namespace {
/** Samples of `milliseconds` at `sample_rate`, the shortest stretch whose RMS
    represents the utterance rather than one consonant blip. */
std::size_t measure_span_samples(std::uint32_t sample_rate,
                                 std::uint32_t milliseconds) {
    return static_cast<std::size_t>(sample_rate) * milliseconds / 1000u;
}

/** Turns the accumulated measurement into the utterance's one gain: target
    over RMS, limited, then lowered so the measured peak stays under the
    ceiling, because a locked gain cannot react to a later louder onset by
    itself. */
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
} // namespace

float normalize_voice_chunk(voice_loudness_lock &lock,
                            std::span<std::int16_t> pcm,
                            std::uint32_t sample_rate, bool closing) {
    if (pcm.empty() || sample_rate == 0u) {
        return lock.gain;
    }

    if (lock.locked) {
        apply_loudness_gain(pcm, lock.gain);
        return lock.gain;
    }

    const double scale = 32767.0;
    double chunk_sum = 0.0;
    double chunk_peak = 0.0;

    for (const std::int16_t sample : pcm) {
        const double value = static_cast<double>(sample) / scale;
        chunk_sum += value * value;
        chunk_peak = std::max(chunk_peak, std::fabs(value));
    }

    const double chunk_rms =
        std::sqrt(chunk_sum / static_cast<double>(pcm.size()));

    /** Silence carries no speech to learn from; counting it would pull the
        locked gain toward the noise floor and then blare the next onset. */
    if (chunk_rms <= voice_gate_rms) {
        return lock.gain;
    }

    lock.sum_squares += chunk_sum;
    lock.measured += pcm.size();
    lock.peak = std::max(lock.peak, chunk_peak);

    const std::size_t needed =
        measure_span_samples(sample_rate, voice_lock_measure_ms);

    if (!closing && lock.measured < needed) {
        return lock.gain;
    }

    lock.gain = static_cast<float>(lock_measured_gain(lock));

    lock.locked = true;

    apply_loudness_gain(pcm, lock.gain);
    return lock.gain;
}
} // namespace manotete::engine::media
