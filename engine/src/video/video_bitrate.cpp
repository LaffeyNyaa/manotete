#include "manotete/engine/video/video_bitrate.h"

#include <algorithm>
#include <cstdint>

namespace manotete::engine::video::video_detail {
std::uint32_t video_bitrate(const video_profile &profile) {
    const std::int64_t pixels_per_second =
        static_cast<std::int64_t>(profile.width) * profile.height *
        profile.frame_rate;

    const std::int64_t target = pixels_per_second / 10;

    return static_cast<std::uint32_t>(
        std::clamp(target, min_video_bitrate, max_video_bitrate));
}
} // namespace manotete::engine::video::video_detail
