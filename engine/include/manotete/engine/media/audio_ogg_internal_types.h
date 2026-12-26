#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_OGG_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_OGG_INTERNAL_TYPES_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace manotete::engine::media {
/// One OGG file held in memory. libvorbisfile's filename entry points open the
/// path as narrow bytes, which cannot reach non-ASCII paths on Windows, so the
/// file is read through the platform layer and decoded from these callbacks.
struct ogg_memory_file {
    std::vector<std::uint8_t> data;
    std::size_t position = 0;
};

/// What one OGG file decodes to: its native rate and its decoded length.
struct ogg_stream_info {
    int rate = 0;
    std::size_t frames = 0;
};

/// One decoded stereo block's channel planes; bundled so a consumer can never
/// receive the two same-typed plane pointers swapped.
struct ogg_planes {
    const float *left = nullptr;
    const float *right = nullptr;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_OGG_INTERNAL_TYPES_H
