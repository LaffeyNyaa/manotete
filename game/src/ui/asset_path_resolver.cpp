#include "manotete/game/ui/asset_path_resolver.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "manotete/game/core/game.h"

namespace manotete::game::ui::detail {
asset_path_resolver &asset_path_resolver::instance() {
    static asset_path_resolver resolver;
    return resolver;
}

const std::string &asset_path_resolver::resolve(core::game &game,
                                                std::string_view relative) {
    const std::string &directory = game.data()->user_dir();

    if (directory != root) {
        entries.clear();
        root = directory;
    }

    const auto found = entries.find(relative);

    if (found != entries.end()) {
        return found->second;
    }

    if (entries.size() >= memo_limit) {
        entries.clear();
    }

    const std::string joined = game.absolute_path(std::string(relative));

    return entries.emplace(std::string(relative), joined).first->second;
}
} // namespace manotete::game::ui::detail
