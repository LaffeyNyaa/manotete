#ifndef MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H
#define MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;

struct scene_edit_adjacent_helpers {
    /// Height the adjacent panel needs below `top` for `width`, so the screen
    /// can size its scroll area before the panel draws.
    static float adjacent_panel_height(frame &frame, const data::scene &item,
                                       float width);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_H
