#include "manotete/game/ui/asset_path.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "manotete/game/core/state.h"

namespace manotete::game::ui {
std::size_t path_hash::operator()(std::string_view path) const {
    return std::hash<std::string_view>{}(path);
}

namespace {
/// A screen asks for the same asset paths every frame, and the join behind the
/// resolution only moves when the store switches its user directory.
struct asset_path_resolver {
    static asset_path_resolver &instance() {
        static asset_path_resolver resolver;
        return resolver;
    }

    const std::string &resolve(core::state &game, std::string_view relative) {
        const std::string &directory = game.data->user_dir();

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

        const std::string joined =
            core::absolute_path(game, std::string(relative));

        return entries.emplace(std::string(relative), joined).first->second;
    }

    static constexpr std::size_t memo_limit = 4096;

    std::string root;

    std::unordered_map<std::string, std::string, path_hash, std::equal_to<>>
        entries;
};
} // namespace

const std::string &resolve_asset_path(core::state &game,
                                      std::string_view relative) {
    return asset_path_resolver::instance().resolve(game, relative);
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

std::string_view screen_asset_path(core::state &game, const std::string &path) {
    if (is_absolute_asset_path(path)) {
        return path;
    }

    return resolve_asset_path(game, path);
}
} // namespace manotete::game::ui
