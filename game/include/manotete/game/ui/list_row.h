#ifndef MANO_GAME_UI_LIST_ROW_H
#define MANO_GAME_UI_LIST_ROW_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// The two toggles a selectable list row animates on: `selected` pins the
/// selected tint, `enabled` gates press and selection.
typedef struct mano_row_look {
    bool selected;
    bool enabled;
} mano_row_look_t;

/// What drawing a list row hands back for the caller's own text.
typedef struct mano_row_paint {
    bool pressed;
    float blend;
} mano_row_paint_t;

/// Paints the shared selectable-row face ladder and reports whether it was
/// pressed; the caller tints its row text with `blend`.
mano_row_paint_t mano_list_row_paint(mano_frame_t *frame, mano_widget_id_t id,
                                     mano_rect_t box, mano_row_look_t look,
                                     float opacity);

#endif // MANO_GAME_UI_LIST_ROW_H
