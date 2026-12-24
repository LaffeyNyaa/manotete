#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_PCM_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_PCM_H

#include <cstddef>
#include <vector>

namespace manotete::engine::media::audio_detail {
/// Resamples interleaved samples that hold `channels` channels from `rate` to
/// `target_rate`, keeping the interleaving.
/// @throws std::bad_alloc when a container or string grows.
std::vector<float> resample_interleaved(const std::vector<float> &samples,
                                        std::size_t channels, int rate,
                                        int target_rate);

std::vector<float> downmix_stereo(const std::vector<float> &samples);

/// @param mean Mean-square level of the signal.
/// @return Gain toward audio_reference_rms clamped to [voice_min_gain,
/// voice_max_gain], or 1.0 for silence.
float gain_from_mean_square(double mean);
} // namespace manotete::engine::media::audio_detail

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_PCM_H
