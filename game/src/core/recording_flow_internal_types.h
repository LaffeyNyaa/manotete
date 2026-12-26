#ifndef MANOTETE_GAME_CORE_RECORDING_FLOW_INTERNAL_TYPES_H
#define MANOTETE_GAME_CORE_RECORDING_FLOW_INTERNAL_TYPES_H

#include <string>

namespace manotete::game::core {
/// The library pair one background prune reads, carried the same way.
struct prune_job {
    std::string root;
    std::string keep_directory;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_RECORDING_FLOW_INTERNAL_TYPES_H
