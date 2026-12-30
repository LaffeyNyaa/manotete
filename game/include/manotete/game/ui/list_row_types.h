#ifndef MANO_GAME_UI_LIST_ROW_TYPES_H
#define MANO_GAME_UI_LIST_ROW_TYPES_H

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

#endif // MANO_GAME_UI_LIST_ROW_TYPES_H
