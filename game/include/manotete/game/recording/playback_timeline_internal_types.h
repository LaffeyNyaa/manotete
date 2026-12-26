#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_INTERNAL_TYPES_H

#include <cstddef>
#include <cstdint>

namespace manotete::game::recording::playback_detail {
/// Which voice to start and from what playhead time: both are plain counts, so
/// they travel as one request instead of an adjacent pair a caller could
/// transpose.
struct voice_start {
    std::size_t event = 0;
    std::uint64_t time_ms = 0;
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_INTERNAL_TYPES_H
