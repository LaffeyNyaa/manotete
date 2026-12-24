#include "manotete/engine/media/stereo_clip.h"

namespace manotete::engine::media {
std::size_t stereo_clip::frame_count() const noexcept {
    return samples.size() / 2U;
}
} // namespace manotete::engine::media
