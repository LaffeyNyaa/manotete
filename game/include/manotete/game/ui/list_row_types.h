#ifndef MANOTETE_GAME_UI_LIST_ROW_TYPES_H
#define MANOTETE_GAME_UI_LIST_ROW_TYPES_H

namespace manotete::game::ui {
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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LIST_ROW_TYPES_H
