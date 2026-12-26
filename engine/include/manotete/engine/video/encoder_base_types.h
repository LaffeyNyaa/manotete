#ifndef MANOTETE_ENGINE_VIDEO_ENCODER_BASE_TYPES_H
#define MANOTETE_ENGINE_VIDEO_ENCODER_BASE_TYPES_H

#include <cstdint>

namespace manotete::engine::video::video_detail {
/// One video frame and its presentation timing in the platform's tick base.
struct video_frame_request {
    const std::uint8_t *rgba = nullptr;
    std::int64_t timestamp = 0;
    std::int64_t duration = 0;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_ENCODER_BASE_TYPES_H
