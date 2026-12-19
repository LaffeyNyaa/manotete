#ifndef MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H
#define MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H

#include <cstddef>
#include <optional>
#include <vector>

#include "manotete/game/ui/map_edit_layout.h"

namespace manotete::engine::ui {
struct frame_state;
} // namespace manotete::engine::ui

namespace manotete::game::core {
struct state;
struct map_editor_state;
} // namespace manotete::game::core

namespace manotete::game::data {
struct map;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct map_state;

/// Fills the metadata panel edit buffers and restores the floor the view shows.
void sync_meta(core::state &game, map_state &view,
               core::map_editor_state &editor, data::map &map_data);

/// Rebuilds the card and link state the canvas draws from the edited map.
void sync_canvas(engine::ui::frame_state &frame, map_state &view,
                 const core::map_editor_state &editor,
                 const data::map &map_data);

void draw_canvas_body(core::state &game, engine::ui::frame_state &frame,
                      map_state &view, data::map &map_data,
                      const map_layout &layout, const canvas_camera &camera,
                      bool assets_ready, std::optional<std::size_t> hovered,
                      bool card_pressed);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H
