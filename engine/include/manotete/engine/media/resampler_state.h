#ifndef MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H
#define MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H

#include <memory>
#include <span>

#include "manotete/engine/media/audio_pcm_internal_types.h"

namespace manotete::engine::media::detail {
/// Owns the speex resampler for one conversion, so its state is released on
/// every exit path and the feed-then-drain loop advances the same state it
/// reads. The default quality (4) is chosen deliberately: its short filter
/// stays cheap for a whole clip while still beating the linear interpolation
/// it replaces.
class resampler_state {
  public:
    /// @param request Channel count and the input and output rates.
    /// @throws std::bad_alloc when speex cannot allocate its state.
    explicit resampler_state(const resample_request &request);

    ~resampler_state();

    resampler_state(const resampler_state &) = delete;
    resampler_state &operator=(const resampler_state &) = delete;
    resampler_state(resampler_state &&) = delete;
    resampler_state &operator=(resampler_state &&) = delete;

    /// Converts the whole interleaved `input` into `output`, feeding the input
    /// first and then draining the filter with silence, so the caller's frame
    /// count is always reached and an upsample never loses its tail.
    /// @param input Interleaved source frames.
    /// @param output Interleaved destination frames the conversion fills.
    /// @throws std::bad_alloc when speex fails to process.
    void run(std::span<const float> input, std::span<float> output) const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::media::detail

#endif // MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H
