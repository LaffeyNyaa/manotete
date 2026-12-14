#ifndef MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H
#define MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;

/** Height the adjacent panel needs below `top` for `width`, so the screen can
    size its scroll area before the panel draws. */
float adjacent_panel_height(frame_state &frame, const data::scene &item,
                            float width);

/** Draws the adjacent scene list with its drag reorder and delete rows and the
    add button; `top` is the top of its section title. */
void draw_adjacent_panel(core::state &game, frame_state &frame,
                         scene_state &view, data::map &map_data,
                         data::scene &item, const rect &area, float top);

/** Draws the add-adjacent dialog while its fade is visible. */
void draw_adjacent_modal(core::state &game, frame_state &frame,
                         scene_state &view);

/** Clears the add-adjacent dialog and closes its dropdown. */
void close_adjacent_dialog(core::state &game, scene_state &view);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H
