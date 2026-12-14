#ifndef MANOTETE_GAME_UI_SCRIPT_ASSETS_H
#define MANOTETE_GAME_UI_SCRIPT_ASSETS_H

#include <cstddef>
#include <string>
#include <vector>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui::script_assets {
/** The cache keys of the background and sprites one scene of the open script
    shows, so a screen can load that scene before revealing it. */
std::vector<std::string> scene_paths(core::state &game, std::size_t scene);

/** The cache keys of every background and sprite the open script shows. */
std::vector<std::string> script_paths(core::state &game);

/** Requests the paths in the background, so a later `ready` finds them
    decoding instead of starting them then. */
void prefetch(core::state &game, const std::vector<std::string> &paths);

/** Requests the paths and reports whether every one is in VRAM or has stopped
    retrying, so a screen can hold black until its images are ready. */
bool ready(core::state &game, const std::vector<std::string> &paths);
} // namespace manotete::game::ui::script_assets

#endif // MANOTETE_GAME_UI_SCRIPT_ASSETS_H
