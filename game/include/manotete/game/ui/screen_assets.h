#ifndef MANOTETE_GAME_UI_SCREEN_ASSETS_H
#define MANOTETE_GAME_UI_SCREEN_ASSETS_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/core/state.h"

namespace manotete::game::ui {
/** Requests the screen's textures and reports when all have settled. */
bool screen_assets_ready(core::state &game, core::screen target);

/** The same check for a list that persists between frames: `paths` and
    `revision` cache the screen's texture paths until a package import changes
    the data, so a large list is not rebuilt on every frame while it loads. */
bool screen_assets_ready(core::state &game, core::screen target,
                         std::vector<std::string> &paths,
                         std::size_t &revision);

/** Requests these stored paths and reports when all have settled; a path may
    already be a cache key, so a screen that keeps its list between frames does
    not resolve it again every frame. */
bool screen_paths_ready(core::state &game,
                        const std::vector<std::string> &paths);

void release_screen_assets(core::state &game, core::screen from);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREEN_ASSETS_H
