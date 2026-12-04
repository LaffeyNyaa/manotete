#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "mano/engine/ui/frame.h"

#include "mano/game/play/room.h"
#include "mano/game/ui/state.h"

namespace mano::game::core {
struct state;
}

namespace mano::game::ui {

/** The stage textures the backdrop resolved, so an unchanged image is not
    measured again every frame. Each sprite keeps the incoming and the outgoing
    expression so they can cross-fade. */
struct menu_stage_images {
    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, std::array<stage_image, 2>> sprites;
};

/** Draws the watched scene's image and its standing sprites into the viewport.
 */
void draw_menu_stage(core::state &game, engine::ui::frame_state &frame,
                     const play::room &room, int scene,
                     menu_stage_images &images);

/** Covers the stage with a watched-scene switch mask; a non-positive alpha
    draws nothing. */
void draw_menu_stage_mask(engine::ui::frame_state &frame, float alpha);

} // namespace mano::game::ui
