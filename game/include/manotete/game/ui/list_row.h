#ifndef MANOTETE_GAME_UI_LIST_ROW_H
#define MANOTETE_GAME_UI_LIST_ROW_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/list_row_types.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

struct list_row_helpers {
    /// Paints one selectable list row face -- the control/selected colour
    /// ladder every list in the game shares -- so a screen never redraws it
    /// inline. The caller draws the row's text with the returned `blend`.
    static row_paint list_row(frame &frame, const widget_id &id,
                              const rect &box, const row_look &look,
                              float opacity = 1.0F);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LIST_ROW_H
