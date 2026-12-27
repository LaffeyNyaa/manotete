#include "manotete/engine/media/audio_music.h"

#include <cstddef>

namespace manotete::engine::media {
music_ring::music_ring(std::size_t frames) : data(frames * 2U) {}

std::size_t music_ring::capacity() const { return data.size() / 2U; }
} // namespace manotete::engine::media
