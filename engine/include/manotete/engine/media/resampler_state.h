#ifndef MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H
#define MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H

#include <cstddef>
#include <memory>
#include <span>

namespace manotete::engine::media {
/// Owns the speex resampler for one conversion, so its state is released on
/// every exit path and the feed-then-drain loop advances the same state it
/// reads. The default quality (4) is chosen deliberately: its short filter
/// stays cheap for a whole clip while still beating the linear interpolation
/// it replaces.
class resampler_state {
  public:
    /// The three numbers one conversion is described by: its channel count and
    /// the input and output sample rates. Bundled because they only mean
    /// something together, so a caller cannot hand the rate where the target
    /// rate belongs.
    struct resample_request {
        std::size_t channels = 0;
        int rate = 0;
        int target_rate = 0;
    };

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
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_RESAMPLER_STATE_H
