#ifndef MANOTETE_GAME_UI_MAP_EDIT_LAYOUT_H
#define MANOTETE_GAME_UI_MAP_EDIT_LAYOUT_H

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::color;
using engine::ui::rect;

struct map_layout {
    rect meta;
    rect meta_scroll;
    rect meta_content;
    rect canvas;
    rect canvas_inner;
    rect canvas_hot;
};

struct canvas_camera {
    rect origin;
    float pan_x = 0.0F;
    float pan_y = 0.0F;
    float ratio = 1.0F;
    float opacity = 1.0F;
};

/** The canvas overlays must sit in the boxes the pointer handling tests, so the
    screen and the overlay drawing read the same offsets. */
inline constexpr float floor_left = 8.0F;

inline constexpr float floor_top = 8.0F;
inline constexpr float floor_width = 180.0F;

inline constexpr float coordinates_top = 8.0F;
inline constexpr float coordinates_right = 12.0F;
inline constexpr float coordinates_height = 38.0F;
inline constexpr float coordinates_width = 400.0F;

/** The gap the storey dropdown keeps from the canvas' right edge once its
    wanted width no longer fits. */
inline constexpr float floor_right_gap = 8.0F;

/** The storey dropdown's box: the pointer handling and the overlay drawing
    read one rect, and a canvas narrower than the wanted width clamps it
    instead of letting the control reach past the panel. */
rect floor_overlay_box(const rect &canvas_inner);

/** The coordinate readout's box, clamped to the canvas the same way. */
rect coordinates_overlay_box(const rect &canvas_inner);

/** The fill the metadata panel and the canvas panel share. */
const color canvas_face = engine::ui::theme::panel;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_LAYOUT_H
