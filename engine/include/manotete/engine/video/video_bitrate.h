#ifndef MANOTETE_ENGINE_VIDEO_VIDEO_BITRATE_H
#define MANOTETE_ENGINE_VIDEO_VIDEO_BITRATE_H

#include <cstdint>

namespace manotete::engine::video::video_detail {
inline constexpr std::int64_t min_video_bitrate = 2'000'000;
inline constexpr std::int64_t max_video_bitrate = 40'000'000;

/// The pixel dimensions and frame rate of one export, bundled because three
/// adjacent ints let the frame rate land in a dimension slot.
struct video_profile {
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};

/// Target H.264 bitrate: a tenth of the raw pixel rate, kept inside the range
/// the platform encoders accept at every offered export resolution.
std::uint32_t video_bitrate(const video_profile &profile);
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_VIDEO_BITRATE_H
