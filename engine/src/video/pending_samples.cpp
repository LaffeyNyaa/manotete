#include "manotete/engine/video/pending_samples.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

namespace manotete::engine::video::video_detail {

bool append_pending_sample(pending_samples &pending, bool video,
                           const AMediaCodecBufferInfo &info,
                           const std::uint8_t *data) {
    const std::size_t size = static_cast<std::size_t>(info.size);

    if (pending.bytes + size > pending.limit) {
        return false;
    }

    pending_sample sample;
    sample.video = video;
    sample.presentation_time = info.presentationTimeUs;
    sample.flags = info.flags;
    sample.bytes.assign(data, data + size);

    pending.samples.push_back(std::move(sample));
    pending.bytes += size;

    return true;
}

bool flush_pending_samples(pending_samples &pending, AMediaMuxer *muxer,
                           ssize_t video_track, ssize_t audio_track) {
    for (const pending_sample &sample : pending.samples) {
        const ssize_t track = sample.video ? video_track : audio_track;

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

    pending.samples.clear();
    pending.bytes = 0;

    return true;
}

} // namespace manotete::engine::video::video_detail
