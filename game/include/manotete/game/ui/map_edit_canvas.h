#ifndef MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H
#define MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H

#include <cstddef>
#include <optional>
#include <vector>

#include "manotete/game/ui/map_edit_layout.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
struct map_editor_state;
} // namespace manotete::game::core

namespace manotete::game::data {
struct map;
} // namespace manotete::game::data

namespace manotete::game::ui {
struct map_state;

struct map_edit_canvas_helpers {
    /// Rebuilds the card and link state the canvas draws from the edited map.
    static void sync_canvas(engine::ui::frame &frame, map_state &view,
                            const core::map_editor_state &editor,
                            const data::map &map_data);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_CANVAS_H
