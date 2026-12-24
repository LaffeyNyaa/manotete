#ifndef MANOTETE_GAME_UI_LIST_ROW_H
#define MANOTETE_GAME_UI_LIST_ROW_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_id;

/// The two toggles a selectable list row animates on, bundled so a call can
/// never swap them: `selected` pins the selected tint, `enabled` gates press
/// and selection the way every disabled row does.
struct row_look {
    bool selected = false;
    bool enabled = true;
};

/// What drawing a list row hands back for the caller's own text: whether it was
/// pressed this frame, and the selection blend the face interpolated with, so a
/// label can tint identically without re-reading the widget state.
struct row_paint {
    bool pressed;
    float blend;
};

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
