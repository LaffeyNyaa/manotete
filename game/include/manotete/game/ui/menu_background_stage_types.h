#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_TYPES_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_TYPES_H

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "manotete/game/ui/play_view_types.h"

namespace manotete::game::ui {
/// The stage textures the backdrop resolved, so an unchanged image is not
/// measured again every frame. Each sprite keeps the incoming and the outgoing
/// expression so they can cross-fade.
struct menu_stage_images {
    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_TYPES_H
