#ifndef MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H
#define MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

namespace manotete::engine::video::video_detail {
/// One encoded packet held back until the muxer has every track it will get.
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

/// The muxer track indexes a sample set belongs to; a track that never
/// appeared stays negative so its packets are dropped rather than misfiled.
struct pending_tracks {
    ssize_t video = -1;
    ssize_t audio = -1;
};

/// @return False once appending would pass the buffer limit.
/// @throws std::bad_alloc when a container or string grows.
bool append_pending_sample(pending_samples &pending, bool video,
                           const AMediaCodecBufferInfo &info,
                           const std::uint8_t *data);

/// Writes the held packets in order, skipping tracks that never appeared.
bool flush_pending_samples(pending_samples &pending, AMediaMuxer *muxer,
                           const pending_tracks &tracks);
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H
