#include "manotete/engine/media/resampler_state.h"

#include <algorithm>
#include <cstddef>
#include <new>
#include <span>

#include <speex/speex_resampler.h>

namespace manotete::engine::media::detail {
namespace {
constexpr std::size_t resample_chunk_frames = 4096;
} // namespace

struct resampler_state::impl {
    /// @throws std::bad_alloc when speex cannot allocate its state.
    explicit impl(const resample_request &request)
        : channels(request.channels) {
        int error = RESAMPLER_ERR_SUCCESS;

        state =
            speex_resampler_init(static_cast<spx_uint32_t>(channels),
                                 static_cast<spx_uint32_t>(request.rate),
                                 static_cast<spx_uint32_t>(request.target_rate),
                                 SPEEX_RESAMPLER_QUALITY_DEFAULT, &error);

        if (state == nullptr || error != RESAMPLER_ERR_SUCCESS) {
            if (state != nullptr) {
                speex_resampler_destroy(state);
            }

            throw std::bad_alloc();
        }
    }

    ~impl() { speex_resampler_destroy(state); }

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    std::size_t channels = 0;
    SpeexResamplerState *state = nullptr;
};

resampler_state::resampler_state(const resample_request &request)
    : impl_(std::make_unique<impl>(request)) {}

resampler_state::~resampler_state() = default;

void resampler_state::run(std::span<const float> input,
                          std::span<float> output) const {
    const std::size_t channels = impl_->channels;
    const std::size_t out_frames = output.size() / channels;

    std::size_t fed = 0;
    std::size_t written = 0;
    std::size_t available = input.size() / channels;

    while (written < out_frames) {
        const bool draining = available == 0;

        const std::size_t request =
            draining ? resample_chunk_frames
                     : std::min(available, resample_chunk_frames);

        auto in_len = static_cast<spx_uint32_t>(request);

        auto out_len = static_cast<spx_uint32_t>(
            std::min(out_frames - written, resample_chunk_frames));

        const float *source =
            draining ? nullptr : input.subspan(fed * channels).data();

        const int result = speex_resampler_process_interleaved_float(
            impl_->state, source, &in_len,
            output.subspan(written * channels).data(), &out_len);

        if (result != RESAMPLER_ERR_SUCCESS) {
            throw std::bad_alloc();
        }

        if (!draining) {
            fed += in_len;
            available -= in_len;
        }

        written += out_len;

        if (in_len == 0 && out_len == 0) {
            break;
        }
    }
}
} // namespace manotete::engine::media::detail
