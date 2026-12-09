#pragma once

#include <algorithm>
#include <cstdint>

namespace manotete::engine::video::video_detail {

constexpr std::int64_t min_video_bitrate = 2'000'000;
constexpr std::int64_t max_video_bitrate = 40'000'000;

/** Target H.264 bitrate: a tenth of the raw pixel rate, kept inside the range
    the platform encoders accept at every offered export resolution. */
constexpr std::uint32_t video_bitrate(int width, int height, int frame_rate) {
    const std::int64_t pixels_per_second =
        static_cast<std::int64_t>(width) * height * frame_rate;

    const std::int64_t target = pixels_per_second / 10;

    return static_cast<std::uint32_t>(
        std::clamp(target, min_video_bitrate, max_video_bitrate));
}

} // namespace manotete::engine::video::video_detail
