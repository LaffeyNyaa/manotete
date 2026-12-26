#include <string>

#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_importer.h"

namespace manotete::game::data {
package_result package_ops::import_map(const store &data,
                                       const std::string &package_path,
                                       bool overwrite,
                                       std::string &imported_id) {
    return detail::package_importer::import_entity(
        data, package_path, overwrite, imported_id, package_kind::Map,
        {.category = "maps", .entity_file = "map.json"});
}

package_result package_ops::import_character(const store &data,
                                             const std::string &package_path,
                                             bool overwrite,
                                             std::string &imported_id) {
    return detail::package_importer::import_entity(
        data, package_path, overwrite, imported_id, package_kind::Character,
        {.category = "characters", .entity_file = "character.json"});
}
} // namespace manotete::game::data
