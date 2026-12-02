#pragma once

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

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

} // namespace mano::game::ui
