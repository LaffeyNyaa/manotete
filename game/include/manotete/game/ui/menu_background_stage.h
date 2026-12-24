#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The stage textures the backdrop resolved, so an unchanged image is not
/// measured again every frame. Each sprite keeps the incoming and the outgoing
/// expression so they can cross-fade.
struct menu_stage_images {
    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;
};

struct menu_background_stage_helpers {
    /// Covers the stage with a watched-scene switch mask; a non-positive alpha
    /// draws nothing.
    static void draw_menu_stage_mask(engine::ui::frame &frame, float alpha);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H
