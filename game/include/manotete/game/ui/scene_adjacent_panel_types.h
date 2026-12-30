#ifndef MANO_GAME_UI_SCENE_ADJACENT_PANEL_TYPES_H
#define MANO_GAME_UI_SCENE_ADJACENT_PANEL_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_map_editor_state mano_map_editor_state_t;

typedef struct mano_scene mano_scene_t;

typedef struct mano_scene_state mano_scene_state_t;

/// Pure measurements of the adjacent list panel and its control boxes.
typedef struct mano_scene_adjacent_panel_layout {
    float add_top;
    float remove_width;
    float name_width;
    float rows_top;
    mano_rect_t add_box;
} mano_scene_adjacent_panel_layout_t;

/// Eased hover and press shares of one adjacency row.
typedef struct mano_scene_adjacent_face {
    float name_hover;
    float name_press;
    float remove_hover;
    float remove_press;
} mano_scene_adjacent_face_t;

/// What one adjacency row reported this frame.
typedef struct mano_scene_adjacent_row_result {
    bool pressed;
    bool removed;
} mano_scene_adjacent_row_result_t;

/// Column widths of one adjacency row.
typedef struct mano_scene_adjacent_row_widths {
    float name;
    float remove;
} mano_scene_adjacent_row_widths_t;

#endif // MANO_GAME_UI_SCENE_ADJACENT_PANEL_TYPES_H
