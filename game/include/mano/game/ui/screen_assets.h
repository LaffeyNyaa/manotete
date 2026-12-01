#pragma once

#include <string>
#include <vector>

#include "mano/game/core/state.h"

namespace mano::game::ui {

/** Requests the screen's textures and reports when all have settled. */
bool screen_assets_ready(core::state &game, core::screen target);

/** Requests these stored paths and reports when all have settled; a path may
    already be a cache key, so a screen that keeps its list between frames does
    not resolve it again every frame. */
bool screen_paths_ready(core::state &game,
                        const std::vector<std::string> &paths);

/** Drops the screen's textures and resets that visit's state. */
void release_screen_assets(core::state &game, core::screen from);

} // namespace mano::game::ui
