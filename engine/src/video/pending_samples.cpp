#include "manotete/engine/video/pending_samples.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

namespace manotete::engine::video {
void pending_samples::set_limit(std::size_t value) { limit_ = value; }

std::size_t pending_samples::limit() const { return limit_; }

std::size_t pending_samples::bytes() const { return bytes_; }

const std::vector<pending_sample> &pending_samples::samples() const {
    return samples_;
}

bool pending_samples::append(bool video, const AMediaCodecBufferInfo &info,
                             const std::uint8_t *data) {
    const auto size = static_cast<std::size_t>(info.size);

    if (bytes_ + size > limit_) {
        return false;
    }

    const std::span<const std::uint8_t> payload(data, size);

    pending_sample sample;
    sample.video = video;
    sample.presentation_time = info.presentationTimeUs;
    sample.flags = info.flags;
    sample.bytes.assign(payload.begin(), payload.end());

    samples_.push_back(std::move(sample));
    bytes_ += size;

    return true;
}

bool pending_samples::flush(AMediaMuxer *muxer, const pending_tracks &tracks) {
    for (const pending_sample &sample : samples_) {
        const ssize_t track = sample.video ? tracks.video : tracks.audio;

        if (track < 0) {
            continue;
        }

        AMediaCodecBufferInfo info{};
        info.presentationTimeUs = sample.presentation_time;
        info.flags = sample.flags;
        info.size = static_cast<std::int32_t>(sample.bytes.size());

        if (AMediaMuxer_writeSampleData(muxer, static_cast<std::size_t>(track),
                                        sample.bytes.data(),
                                        &info) != AMEDIA_OK) {
            return false;
        }
    }

    samples_.clear();
    bytes_ = 0;

    return true;
}
} // namespace manotete::engine::video
