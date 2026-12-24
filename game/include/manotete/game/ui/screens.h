#ifndef MANOTETE_GAME_UI_SCREENS_H
#define MANOTETE_GAME_UI_SCREENS_H

#include "manotete/game/core/game.h"

namespace manotete::game::ui {
/// Whether a blocking overlay owns the input, so the screen below takes none.
bool overlay_blocking(const core::game &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREENS_H
