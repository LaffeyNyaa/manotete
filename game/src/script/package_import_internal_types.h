#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_INTERNAL_TYPES_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_INTERNAL_TYPES_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace manotete::game::script {
/// One staged file: the path it lands at inside the script folder and the bytes
/// it carries.
using package_payload = std::pair<std::string, std::vector<std::uint8_t>>;

/// The sub-objects a script package manifest is built from. They travel as
/// one value because three output `json &` in a row assign a map document
/// into the script slot without any type error; a v2 manifest fills only
/// the script.
struct manifest_parts {
    int version = 0;
    nlohmann::ordered_json script;
    nlohmann::ordered_json map;
    nlohmann::ordered_json assets;
};

/// The map id the script was packaged with, and the map name the package
/// wants the import to move it to; both stay empty when the manifest omits
/// them.
struct imported_map_ids {
    std::string old_id;
    std::string new_id;
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_INTERNAL_TYPES_H
