#ifndef MANOTETE_ENGINE_MEDIA_STEREO_CLIP_H
#define MANOTETE_ENGINE_MEDIA_STEREO_CLIP_H

#include <cstddef>
#include <vector>

namespace manotete::engine::media {
/// A decoded stereo clip; samples are interleaved left, right.
struct stereo_clip {
    std::vector<float> samples;
    int sample_rate = 0;

    /// @return Number of interleaved stereo frames in the clip.
    [[nodiscard]] std::size_t frame_count() const noexcept;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_STEREO_CLIP_H
