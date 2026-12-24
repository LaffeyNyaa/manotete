#include "manotete/engine/video/encoder_base.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>

namespace manotete::engine::video::video_detail {
struct encoder_base::impl {
    encoder_error error = encoder_error::None;
    bool finished = false;
    bool cancelled = false;
    int frame_rate = 0;
    std::int64_t frame_index = 0;
    std::int64_t audio_frames = 0;
};

encoder_base::encoder_base() : impl_(std::make_unique<impl>()) {}

encoder_base::~encoder_base() = default;

bool encoder_base::open(const encoder::config &settings) {
    if (settings.path.empty() || settings.width <= 0 || settings.height <= 0 ||
        settings.frame_rate <= 0) {
        return fail(encoder_error::OpenFailed);
    }

    impl_->frame_rate = settings.frame_rate;

    if (!do_open(settings) && impl_->error == encoder_error::None) {
        return fail(encoder_error::OpenFailed);
    }

    return impl_->error == encoder_error::None;
}

bool encoder_base::write_video(const std::uint8_t *rgba) {
    if (impl_->cancelled || impl_->finished || rgba == nullptr) {
        return fail(encoder_error::VideoFailed);
    }

    const std::int64_t base = time_base();

    const video_frame_request request{
        .rgba = rgba,
        .timestamp = impl_->frame_index * base / impl_->frame_rate,
        .duration = base / impl_->frame_rate,
    };

    if (!do_write_video(request)) {
        return impl_->error == encoder_error::None
                   ? fail(encoder_error::VideoFailed)
                   : false;
    }

    ++impl_->frame_index;
    return true;
}

bool encoder_base::write_audio(const std::int16_t *pcm, std::size_t frames) {
    if (frames == 0) {
        return true;
    }

    if (impl_->cancelled || impl_->finished || pcm == nullptr) {
        return fail(encoder_error::AudioFailed);
    }

    std::size_t offset = 0;

    while (offset < frames) {
        const std::size_t chunk =
            std::min(frames - offset, encoder_audio_chunk_frames);

        if (!do_write_audio(
                std::next(pcm, static_cast<std::ptrdiff_t>(
                                   offset * encoder_audio_channels)),
                chunk)) {
            return impl_->error == encoder_error::None
                       ? fail(encoder_error::AudioFailed)
                       : false;
        }

        offset += chunk;
    }

    return true;
}

bool encoder_base::finish() {
    if (impl_->cancelled || impl_->finished) {
        return fail(encoder_error::FinishFailed);
    }

    const bool finalized = do_finish();

    if (finalized) {
        impl_->finished = true;
    } else if (impl_->error == encoder_error::None) {
        fail(encoder_error::FinishFailed);
    }

    return finalized && impl_->error == encoder_error::None;
}

void encoder_base::cancel() {
    if (impl_->cancelled || impl_->finished) {
        return;
    }

    impl_->cancelled = true;
    do_cancel();
}

encoder_error encoder_base::error() const { return impl_->error; }

bool encoder_base::fail(encoder_error failure) {
    if (impl_->error == encoder_error::None) {
        impl_->error = failure;
    }

    return false;
}

bool encoder_base::has_video_frames() const { return impl_->frame_index > 0; }

bool encoder_base::has_audio_frames() const { return impl_->audio_frames > 0; }

std::int64_t encoder_base::audio_timestamp() const {
    return impl_->audio_frames * time_base() / encoder_audio_rate;
}

void encoder_base::advance_audio_frames(std::int64_t frames) {
    impl_->audio_frames += frames;
}
} // namespace manotete::engine::video::video_detail
