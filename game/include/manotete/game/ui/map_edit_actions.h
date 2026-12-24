#ifndef MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H
#define MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H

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

struct map_edit_actions_helpers {
    static void draw_floor_dropdown(engine::ui::frame &frame,
                                    core::map_editor_state &editor,
                                    map_state &view, const map_layout &layout,
                                    bool assets_ready,
                                    const std::vector<float> &floors);

    static void draw_coordinates(engine::ui::frame &frame,
                                 const map_layout &layout,
                                 const core::map_editor_state &editor,
                                 float unit, bool assets_ready);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H
