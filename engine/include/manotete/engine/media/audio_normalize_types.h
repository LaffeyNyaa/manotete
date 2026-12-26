#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H

#include <cstddef>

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
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
