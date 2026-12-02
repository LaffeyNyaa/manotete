#pragma once

#include <vector>

namespace mano::engine::media::audio_detail {

/** Resamples interleaved stereo samples from `rate` to `target_rate`. */
std::vector<float> resample_stereo(const std::vector<float> &samples, int rate,
                                   int target_rate);

/** Gain that maps a mean-square level to audio_reference_rms, clamped to
    [0.30, 16.0]; 1.0 for silence. */
float gain_from_mean_square(double mean);

} // namespace mano::engine::media::audio_detail
