#ifndef MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H
#define MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>

namespace manotete::engine::video {
/// One encoded packet held back until the muxer has every track it will get.
struct pending_sample {
    bool video = false;
    std::int64_t presentation_time = 0;
    std::uint32_t flags = 0;
    std::vector<std::uint8_t> bytes;
};

/// The muxer track indexes a sample set belongs to; a track that never
/// appeared stays negative so its packets are dropped rather than misfiled.
struct pending_tracks {
    ssize_t video = -1;
    ssize_t audio = -1;
};

/// Encoded packets held back until the muxer has every track it will get.
class pending_samples {
  public:
    /// Sets the maximum number of packet bytes this buffer may hold.
    void set_limit(std::size_t value);

    /// @return The maximum number of packet bytes this buffer may hold.
    [[nodiscard]] std::size_t limit() const;

    /// @return Bytes currently held.
    [[nodiscard]] std::size_t bytes() const;

    /// @return Held packets in write order.
    [[nodiscard]] const std::vector<pending_sample> &samples() const;

    /// @return False once appending would pass the buffer limit.
    /// @throws std::bad_alloc when a container or string grows.
    bool append(bool video, const AMediaCodecBufferInfo &info,
                const std::uint8_t *data);

    /// Writes the held packets in order, skipping tracks that never appeared.
    bool flush(AMediaMuxer *muxer, const pending_tracks &tracks);

  private:
    std::vector<pending_sample> samples_;
    std::size_t bytes_ = 0;
    std::size_t limit_ = 0;
};
} // namespace manotete::engine::video

#endif // MANOTETE_ENGINE_VIDEO_PENDING_SAMPLES_H
