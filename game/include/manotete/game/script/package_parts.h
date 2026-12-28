#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_PARTS_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_PARTS_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"

/// The pieces a script package shares between converting the document to and
/// from its JSON form, writing it out and reading it back: the manifest shape,
/// the two failure constructors and the atomic byte writer.
namespace manotete::game::script {
using json = nlohmann::ordered_json;

/// Version 2 packages carry the script's own folder tree, snapshot sidecars
/// included, under `data/`; version 1 packages carried a flat asset list.
inline constexpr int package_version = 2;

/// The manifest version a v1 package declares, kept for reading old packages.
inline constexpr int package_version_v1 = 1;

inline constexpr std::string_view manifest_name = "manifest.json";

/// The entry prefix a v1 package keeps its asset list under, kept for reading
/// old packages; version 2 entries live under `data/` instead.
inline constexpr std::string_view asset_prefix = "assets/";

/// The entry prefix every version 2 payload sits under.
inline constexpr std::string_view data_prefix = "data/";

/// One file an import replaces, kept so a later failure can restore it or
/// delete a file that did not exist before.
struct pending_write {
    std::string path;
    bool had_original = false;
    std::vector<std::uint8_t> original;
};

package_result fail(std::string_view key);
package_result fail_named(std::string_view key, const std::string &name);

bool write_bytes(const std::string &path,
                 const std::vector<std::uint8_t> &bytes);

/// Reads the script document out of a package's JSON manifest.
class package_json_codec {
  public:
    /// @param root JSON object carrying the script document.
    /// @param out Receives the decoded document on success.
    /// @return Whether the root was a well-formed script object.
    /// @throws std::bad_alloc when building the document allocates.
    static bool script_from_json(const json &root, data::script_document &out);
};

json script_to_json(const data::script_document &script);
json map_to_json(const data::map *map_data);
const data::map *find_map(const data::store &data, std::string_view id);
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_PARTS_H
