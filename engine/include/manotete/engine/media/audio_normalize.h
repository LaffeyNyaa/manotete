#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/engine/media/audio.h"

namespace manotete::engine::media {
/// Loudness every voice source is driven toward; aliases the music reference so
/// one constant tunes both. Higher would make quiet online sources distort.
inline constexpr float voice_target_rms = audio_reference_rms;

/// Blocks quieter than this count as silence, so normalization never lifts a
/// noise floor.
inline constexpr float voice_gate_rms = 0.02F;

/// Loudest attenuation and boost the normalizer may apply.
inline constexpr float voice_min_gain = 0.30F;

inline constexpr float voice_max_gain = 16.0F;

/// Level above which a normalized sample is soft-clipped. A hard ceiling
/// compressed the whole upper waveform and added harmonics, so only the slice
/// that would exceed full scale is rounded off.
inline constexpr float voice_clip_knee = 0.95F;

/// Non-silent audio an utterance must deliver before its gain locks. A single
/// short chunk is usually a consonant blip, not representative loudness.
inline constexpr std::uint32_t voice_lock_measure_ms = 50;

/// Gain bounds of the per-utterance lock. Tighter than the music-wide clamp so
/// one lock can never lift a quiet utterance's noise floor to a shout.
inline constexpr float voice_lock_min_gain = 0.25F;

inline constexpr float voice_lock_max_gain = 4.0F;

/// A locked gain is lowered to keep the measured peak under this level, so a
/// loud onset cannot drive later samples into hard clipping.
inline constexpr float voice_lock_peak_ceiling = 0.99F;

/// Whole-clip paths only; the live utterance lock uses its own tighter bounds.
/// @param rms RMS of a whole block on the 0..1 sample scale.
/// @return Gain toward voice_target_rms clamped to [voice_min_gain,
/// voice_max_gain], or 1.0 for silence.
float voice_loudness_gain(float rms);

/// @return RMS of 16-bit mono PCM on the 0..1 sample scale, or 0 for empty
/// input.
float pcm16_rms(const std::int16_t *samples, std::size_t count);

/// Loudness-lock state of one utterance: the gain is measured from its first
/// enough audio and reused for every later chunk, because a tracking gain
/// moved between chunks while the listener heard the same sentence, which is
/// the swell-and-fade the per-chunk AGC produced. Plain data so the streaming
/// pipeline owns one per request without touching a device or the network.
struct voice_loudness_lock {
    double sum_squares = 0.0;
    double peak = 0.0;
    std::size_t measured = 0;
    float gain = 1.0F;
    bool locked = false;
};

/// Scales and soft-clips voice samples under a per-utterance loudness lock.
class voice_normalizer {
  public:
    /// Scales `samples` by `gain` in place and soft-clips above
    /// voice_clip_knee.
    static void apply_gain(std::span<std::int16_t> samples, float gain);

    /// Normalizes a whole 16-bit voice clip and returns the applied gain.
    /// @return Applied gain.
    static float normalize_clip(std::int16_t *samples, std::size_t count);

    /// Normalizes a whole float voice clip in place.
    /// @return Applied gain.
    static void normalize_clip(float *samples, std::size_t count);

    /// Scales `pcm` in place by the utterance's gain and returns it.
    /// @return Applied gain; `lock` keeps it fixed for the whole utterance.
    static float normalize_chunk(voice_loudness_lock &lock,
                                 std::span<std::int16_t> pcm,
                                 std::uint32_t sample_rate, bool closing);

    struct clip_fn {
        float operator()(std::int16_t *samples, std::size_t count) const {
            return normalize_clip(samples, count);
        }

        void operator()(float *samples, std::size_t count) const {
            normalize_clip(samples, count);
        }
    };
};

inline constexpr voice_normalizer::clip_fn normalize_voice_clip{};

inline constexpr auto normalize_voice_chunk =
    &voice_normalizer::normalize_chunk;
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_H
