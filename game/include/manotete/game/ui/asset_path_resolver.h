#ifndef MANOTETE_GAME_UI_ASSET_PATH_RESOLVER_H
#define MANOTETE_GAME_UI_ASSET_PATH_RESOLVER_H

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "manotete/game/ui/asset_path.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// A screen asks for the same asset paths every frame, and the join behind the
/// resolution only moves when the store switches its user directory.
class asset_path_resolver {
  public:
    /// The one resolver of this process; the memo is what makes the per-frame
    /// lookups free, so every screen shares it.
    static asset_path_resolver &instance();

    /// The absolute path of `relative`, memoized until the user directory
    /// changes.
    /// @throws std::bad_alloc when the memo or the joined path grows.
    const std::string &resolve(core::game &game, std::string_view relative);

  private:
    static constexpr std::size_t memo_limit = 4096;

    std::string root;

    std::unordered_map<std::string, std::string, path_hash, std::equal_to<>>
        entries;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ASSET_PATH_RESOLVER_H
