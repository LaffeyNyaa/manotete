#pragma once

#include <cstdint>

namespace manotete::engine::video::video_detail {

inline constexpr std::int64_t min_video_bitrate = 2'000'000;
inline constexpr std::int64_t max_video_bitrate = 40'000'000;

/** Target H.264 bitrate: a tenth of the raw pixel rate, kept inside the range
    the platform encoders accept at every offered export resolution. */
std::uint32_t video_bitrate(int width, int height, int frame_rate);

} // namespace manotete::engine::video::video_detail
