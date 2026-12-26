#ifndef MANOTETE_GAME_EDITOR_PACKAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_EDITOR_PACKAGE_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/game/data/character.h"
#include "manotete/game/data/map.h"

namespace manotete::game::core {
/// Which package job owns the shared busy flags, so the two state fields the
/// UI reads can never drift apart.
enum class package_job_kind : std::uint8_t { None, Import, Export };

/// The entity one export packages, copied once before the worker starts so
/// the worker never reads the store while the main thread edits it.
struct export_snapshot {
    bool is_map = false;
    data::map map_data;
    data::character character_data;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_EDITOR_PACKAGE_INTERNAL_TYPES_H
