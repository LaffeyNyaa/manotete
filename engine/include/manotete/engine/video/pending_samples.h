#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

namespace manotete::engine::video::video_detail {

/** One encoded packet held back until the muxer has every track it will get. */
struct pending_sample {
    bool video = false;
    std::int64_t presentation_time = 0;
    std::uint32_t flags = 0;
    std::vector<std::uint8_t> bytes;
};

struct pending_samples {
    std::vector<pending_sample> samples;
    std::size_t bytes = 0;
    std::size_t limit = 0;
};

/** Appends a copy of the packet; false once the buffer would pass the limit. */
inline bool append_pending_sample(pending_samples &pending, bool video,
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

/** Writes the held packets in order, skipping tracks that never appeared. */
inline bool flush_pending_samples(pending_samples &pending, AMediaMuxer *muxer,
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
