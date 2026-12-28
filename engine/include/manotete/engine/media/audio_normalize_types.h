#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H

#include <cstddef>
#include <cstdint>
#include <span>

namespace manotete::engine::media {
/// Everything a chunk normalizer needs besides its lock: the rate the ramp
/// length is measured at and whether this chunk ends the utterance.
struct normalize_params {
    std::uint32_t sample_rate = 0;
    bool closing = false;
};

/// Loudness-lock state of one utterance: the gain is measured from its first
/// enough audio and reused for every later chunk, because a tracking gain
/// moved between chunks while the listener heard the same sentence, which is
/// the swell-and-fade the per-chunk AGC produced. Only its own member
/// functions mutate it, so the streaming pipeline owns one per request.
class voice_loudness_lock {
  public:
    /// @return True once this utterance's gain has been locked.
    [[nodiscard]] bool locked() const;

    /// @return The gain locked for this utterance.
    [[nodiscard]] float gain() const;

    /// @return The gain the stream was actually scaled by last; the applied
    /// gain walks toward `gain()` instead of jumping, because a chunk scaled
    /// at unity and the next one scaled at a 4x lock is an audible step.
    [[nodiscard]] float applied_gain() const;

    /// @return Number of samples that contributed to the current measurement.
    [[nodiscard]] std::size_t measured() const;

    /// Sets the gain the stream was last scaled by.
    void set_applied_gain(float value);

    /// Measures one chunk and locks the gain once enough non-silent audio has
    /// accumulated; silence carries no speech to learn from.
    void accumulate_chunk(std::span<const std::int16_t> pcm,
                          const normalize_params &params);

    /// Scales one chunk with the applied gain gliding toward the locked gain.
    void ramp_and_apply(std::span<std::int16_t> pcm,
                        const normalize_params &params);

  private:
    [[nodiscard]] double measured_gain() const;

    double sum_squares_ = 0.0;
    double peak_ = 0.0;
    std::size_t measured_ = 0;
    float gain_ = 1.0F;
    bool locked_ = false;
    float applied_gain_ = 1.0F;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
