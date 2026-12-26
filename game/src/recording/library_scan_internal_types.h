#ifndef MANOTETE_GAME_RECORDING_LIBRARY_SCAN_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_LIBRARY_SCAN_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/game/recording/library.h"

namespace manotete::game::recording {
/// One recording the library may delete to get back under its limits: the entry
/// itself and the byte size measured for it.
struct prune_candidate {
    recording_info info;
    std::uint64_t size = 0;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_LIBRARY_SCAN_INTERNAL_TYPES_H
