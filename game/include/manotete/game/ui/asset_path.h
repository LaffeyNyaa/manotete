#ifndef MANOTETE_GAME_UI_ASSET_PATH_H
#define MANOTETE_GAME_UI_ASSET_PATH_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// Views find their key without building a string first.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const;
};

/// Whether `path` already is an absolute cache key, which session assets such
/// as role previews and the room thumbnail arrive as.
bool is_absolute_asset_path(std::string_view path);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ASSET_PATH_H
