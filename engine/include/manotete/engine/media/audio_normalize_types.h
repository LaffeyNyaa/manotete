#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H

#include <cstddef>
#include <cstdint>

namespace manotete::engine::media {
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

    /// Gain the stream was actually scaled by last. The applied gain walks
    /// toward `gain` instead of jumping, because a chunk scaled at unity and
    /// the next one scaled at a 4x lock is an audible volume step.
    float applied_gain = 1.0F;
};

/// Everything a chunk normalizer needs besides its lock: the rate the ramp
/// length is measured at and whether this chunk ends the utterance.
struct normalize_params {
    std::uint32_t sample_rate = 0;
    bool closing = false;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
