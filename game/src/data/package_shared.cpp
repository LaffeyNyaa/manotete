#include "manotete/game/data/package_shared.h"

#include <string>

#include "manotete/engine/platform/archive.h"

namespace manotete::game::data::package_detail {

bool is_entity_asset(const std::string &relative, const std::string &root) {
    return engine::platform::archive::safe_relative(relative) &&
           relative.size() > root.size() && relative.rfind(root, 0) == 0;
}

} // namespace manotete::game::data::package_detail
