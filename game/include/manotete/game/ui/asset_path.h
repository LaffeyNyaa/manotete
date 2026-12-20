#ifndef MANOTETE_GAME_UI_ASSET_PATH_H
#define MANOTETE_GAME_UI_ASSET_PATH_H

#include <cstddef>
#include <string>
#include <string_view>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/// Views find their key without building a string first.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const;
};

/// Resolves an asset path stored relative to the user directory into the
/// absolute cache key, memoised because a screen asks for the same paths every
/// frame and the join only moves when the store switches its user directory.
const std::string &resolve_asset_path(core::state &game,
                                      std::string_view relative);

/// Whether `path` already is an absolute cache key, which session assets such
/// as role previews and the room thumbnail arrive as.
bool is_absolute_asset_path(std::string_view path);

/// The cache key of a stored asset path: an absolute path passes through
/// unchanged, a relative one joins the user directory.
std::string_view screen_asset_path(core::state &game, const std::string &path);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ASSET_PATH_H
