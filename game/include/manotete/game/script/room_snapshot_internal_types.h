#ifndef MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_INTERNAL_TYPES_H
#define MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_INTERNAL_TYPES_H

#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/script/room_snapshot.h"

namespace manotete::game::script {
/// What one snapshot build has accumulated so far: the packed entries, the
/// names already taken and the total byte count, bundled so a writer never
/// checks one without the others.
struct snapshot_writer {
    std::vector<engine::platform::archive::entry> entries;
    std::unordered_set<std::string> names;
    std::size_t total = 0;
    room_snapshot_result result;
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_INTERNAL_TYPES_H
