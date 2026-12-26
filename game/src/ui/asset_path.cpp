#include "manotete/game/ui/asset_path.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

#include "manotete/game/core/game.h"
#include "manotete/game/ui/asset_path_resolver.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
std::size_t path_hash::operator()(std::string_view path) const {
    return std::hash<std::string_view>{}(path);
}

const std::string &
ui::screen_host::resolve_asset_path(std::string_view relative) const {
    core::game &game = owner();
    return detail::asset_path_resolver::instance().resolve(game, relative);
}

bool is_absolute_asset_path(std::string_view path) {
    if (path.empty()) {
        return false;
    }

    if (path.front() == '/' || path.front() == '\\') {
        return true;
    }

    return path.size() >= 3 && path.at(1) == ':' &&
           (path.at(2) == '/' || path.at(2) == '\\');
}

std::string_view
ui::screen_host::screen_asset_path(const std::string &path) const {
    core::game &game = owner();

    if (is_absolute_asset_path(path)) {
        return path;
    }

    return game.screens_ui().resolve_asset_path(path);
}
} // namespace manotete::game::ui
