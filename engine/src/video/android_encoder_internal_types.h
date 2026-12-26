#ifndef MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::engine::video::video_detail {
/// The frame range one audio write still feeds: the total frame count and the
/// offset the next chunk starts at.
struct audio_chunk_range {
    std::size_t frames = 0;
    std::size_t offset = 0;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_INTERNAL_TYPES_H
