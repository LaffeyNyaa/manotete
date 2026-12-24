#include "manotete/engine/media/clip.h"

namespace manotete::engine::media {
std::size_t clip::frame_count() const noexcept { return samples.size(); }
} // namespace manotete::engine::media
