#include "manotete/engine/video/encoder.h"

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/video/platform_encoder.h"

namespace manotete::engine::video {
struct encoder::impl {
    std::unique_ptr<video_detail::platform_encoder> platform;
    encoder_error error = encoder_error::None;

    bool fail(encoder_error failure) {
        if (error == encoder_error::None) {
            error = failure;
        }

        return false;
    }

    bool fail_from_platform(encoder_error fallback) {
        const encoder_error reported =
            platform ? platform->error() : encoder_error::None;

        return fail(reported == encoder_error::None ? fallback : reported);
    }
};

encoder::encoder() : impl_(std::make_unique<impl>()) {}

encoder::~encoder() = default;

bool encoder_available() { return video_detail::platform_encoder_available(); }

bool encoder::open(const config &settings) {
    impl_->platform = video_detail::create_platform_encoder();

    if (!impl_->platform) {
        return impl_->fail(encoder_error::Unsupported);
    }

    if (!impl_->platform->open(settings)) {
        return impl_->fail_from_platform(encoder_error::OpenFailed);
    }

    impl_->error = encoder_error::None;
    return true;
}

bool encoder::write_video(const std::uint8_t *rgba) {
    if (!impl_->platform) {
        return impl_->fail(encoder_error::Unsupported);
    }

    if (impl_->platform->write_video(rgba)) {
        return true;
    }

    return impl_->fail_from_platform(encoder_error::VideoFailed);
}

bool encoder::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (!impl_->platform) {
        return impl_->fail(encoder_error::Unsupported);
    }

    if (frames == 0) {
        return true;
    }

    if (impl_->platform->write_audio(pcm, frames)) {
        return true;
    }

    return impl_->fail_from_platform(encoder_error::AudioFailed);
}

bool encoder::finish() {
    if (!impl_->platform) {
        return impl_->fail(encoder_error::FinishFailed);
    }

    const bool finalized = impl_->platform->finish();

    if (!finalized) {
        impl_->fail_from_platform(encoder_error::FinishFailed);
    }

    return finalized && impl_->error == encoder_error::None;
}

void encoder::cancel() {
    if (impl_->platform) {
        impl_->platform->cancel();
    }
}

encoder_error encoder::error() const { return impl_->error; }

#if !defined(_WIN32) && !defined(__ANDROID__)

namespace video_detail {
std::unique_ptr<platform_encoder> create_platform_encoder() { return nullptr; }

bool platform_encoder_available() { return false; }
} // namespace video_detail

#endif
} // namespace manotete::engine::video
