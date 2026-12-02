#pragma once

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
    measured again every frame. */
struct menu_stage_images {
    std::string background_path;
    stage_image background;
    std::unordered_map<std::uint32_t, stage_image> sprites;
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
