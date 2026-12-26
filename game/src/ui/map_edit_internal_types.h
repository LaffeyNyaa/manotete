#ifndef MANOTETE_GAME_UI_MAP_EDIT_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MAP_EDIT_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::rect;

/// The two overlay boxes the canvas draws above the map itself.
struct canvas_boxes {
    rect floor;
    rect coordinates;
};

/// Whether the pointer is over the canvas at all, and whether it is over the
/// map itself rather than over a dropdown or the zoom readout.
struct canvas_hover {
    bool area = false;
    bool pointing = false;
};

/// The pointer in map layout coordinates, reported together with the zoom ratio
/// the camera and the scene cards are placed with.
struct canvas_pointer {
    float x;
    float y;
    float ratio;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_INTERNAL_TYPES_H
