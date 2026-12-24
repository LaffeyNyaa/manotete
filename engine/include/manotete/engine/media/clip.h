#ifndef MANOTETE_ENGINE_MEDIA_CLIP_H
#define MANOTETE_ENGINE_MEDIA_CLIP_H

#include <cstddef>
#include <vector>

namespace manotete::engine::media {
/// A decoded mono audio clip; samples run at sample_rate.
struct clip {
    std::vector<float> samples;
    int sample_rate = 0;

    /// @return Number of mono sample frames in the clip.
    [[nodiscard]] std::size_t frame_count() const noexcept;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_CLIP_H
