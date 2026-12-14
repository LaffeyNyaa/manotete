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
    float pan_x = 0.0f;
    float pan_y = 0.0f;
    float ratio = 1.0f;
    float opacity = 1.0f;
};

/** The canvas overlays must sit in the boxes the pointer handling tests, so the
    screen and the overlay drawing read the same offsets. */
inline constexpr float floor_left = 8.0f;

inline constexpr float floor_top = 8.0f;
inline constexpr float floor_width = 180.0f;

inline constexpr float coordinates_top = 8.0f;
inline constexpr float coordinates_right = 12.0f;
inline constexpr float coordinates_height = 38.0f;
inline constexpr float coordinates_width = 400.0f;

/** The fill the metadata panel and the canvas panel share. */
const color canvas_face = engine::ui::theme::panel;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_EDIT_LAYOUT_H
