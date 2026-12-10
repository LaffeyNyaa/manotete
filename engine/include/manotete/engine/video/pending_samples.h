#pragma once

#include <cstddef>
#include <cstdint>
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
bool append_pending_sample(pending_samples &pending, bool video,
                           const AMediaCodecBufferInfo &info,
                           const std::uint8_t *data);

/** Writes the held packets in order, skipping tracks that never appeared. */
bool flush_pending_samples(pending_samples &pending, AMediaMuxer *muxer,
                           ssize_t video_track, ssize_t audio_track);

} // namespace manotete::engine::video::video_detail
