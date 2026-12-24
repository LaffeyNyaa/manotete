#include "manotete/game/data/package_shared.h"

#include <string>

#include "manotete/engine/platform/archive.h"

namespace manotete::game::data {
bool package_detail::is_entity_asset(const std::string &relative,
                                     const std::string &root) {
    return engine::platform::archive::archive_io::safe_relative(relative) &&
           relative.size() > root.size() && relative.starts_with(root);
}
} // namespace manotete::game::data
