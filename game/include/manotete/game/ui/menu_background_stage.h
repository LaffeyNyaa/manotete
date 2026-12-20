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

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/// The stage textures the backdrop resolved, so an unchanged image is not
/// measured again every frame. Each sprite keeps the incoming and the outgoing
/// expression so they can cross-fade.
struct menu_stage_images {
    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;
};

/// Draws the watched scene's image and its standing sprites into the viewport.
void draw_menu_stage(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, std::optional<int> scene,
                     menu_stage_images &images);

/// Covers the stage with a watched-scene switch mask; a non-positive alpha
/// draws nothing.
void draw_menu_stage_mask(engine::ui::frame_state &frame, float alpha);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_STAGE_H
