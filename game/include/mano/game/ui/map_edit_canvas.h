#pragma once

#include <vector>

#include "mano/game/ui/map_edit_layout.h"

namespace mano::engine::ui {

struct frame_state;

} // namespace mano::engine::ui

namespace mano::game::core {

struct state;
struct map_editor_state;

} // namespace mano::game::core

namespace mano::game::data {

struct map;

} // namespace mano::game::data

namespace mano::game::ui {

struct map_state;

/** Fills the metadata panel edit buffers and restores the floor the view shows.
 */
void sync_meta(core::state &game, map_state &view,
               core::map_editor_state &editor, data::map &map_data,
               const std::vector<float> &floors);

/** Rebuilds the card and link state the canvas draws from the edited map. */
void sync_canvas(engine::ui::frame_state &frame, map_state &view,
                 const core::map_editor_state &editor,
                 const data::map &map_data);

/** Draws the canvas panel with its scene cards and the links between them. */
void draw_canvas_body(core::state &game, engine::ui::frame_state &frame,
                      map_state &view, data::map &map_data,
                      const map_layout &layout, const canvas_camera &camera,
                      bool assets_ready, int hovered, bool card_pressed);

} // namespace mano::game::ui
