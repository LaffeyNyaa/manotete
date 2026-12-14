#ifndef MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H
#define MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H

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

void draw_floor_dropdown(engine::ui::frame_state &frame,
                         core::map_editor_state &editor, map_state &view,
                         const map_layout &layout, bool assets_ready,
                         const std::vector<float> &floors);

void draw_coordinates(engine::ui::frame_state &frame, const map_layout &layout,
                      const core::map_editor_state &editor, float unit,
                      bool assets_ready);

void draw_context_menu(core::state &game, engine::ui::frame_state &frame,
                       core::map_editor_state &editor, map_state &view,
                       data::map &map_data, const map_layout &layout);

void draw_modals(core::state &game, engine::ui::frame_state &frame,
                 map_state &view);

void draw_map_music_modal(core::state &game, engine::ui::frame_state &frame,
                          map_state &view);

/** Stops the preview this screen started and hands the audible music back to
    the owner that had it, instead of silencing it. */
void stop_music_preview(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_ACTIONS_H
