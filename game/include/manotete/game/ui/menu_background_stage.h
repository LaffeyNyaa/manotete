#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/menu_background_stage_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
struct menu_background_stage_helpers {
    /// Covers the stage with a watched-scene switch mask; a non-positive alpha
    /// draws nothing.
    static void draw_menu_stage_mask(engine::ui::frame &frame, float alpha);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H
