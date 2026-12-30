#ifndef MANO_GAME_UI_SCRIPT_BAR_CONTROLS_TYPES_H
#define MANO_GAME_UI_SCRIPT_BAR_CONTROLS_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_script_state mano_script_state_t;

/// Number of operation buttons on each script edit bar row.
#define MANO_SCRIPT_BAR_OPS 6U

/// Pure horizontal measurements of one script edit bar row.
typedef struct mano_script_bar_row_layout {
    float nav_width;
    float readout_width;
    float x;
    float op_widths[MANO_SCRIPT_BAR_OPS];
} mano_script_bar_row_layout_t;

/// Pure horizontal measurements of the top bar buttons and saved readout.
typedef struct mano_script_top_bar_layout {
    float saved_width;
    float saved_left;
    float preview_width;
    float stop_width;
    float buttons_left;
    bool export_supported;
    bool preview;
    bool export_ready;
    bool preview_scene_ready;
    bool preview_script_ready;
} mano_script_top_bar_layout_t;

/// The three horizontal anchors the top bar layout measures against, bundled
/// so adjacent floats cannot trade places at a call site.
typedef struct mano_script_top_bar_geometry {
    float right_edge;
    float saved_width;
    float width;
} mano_script_top_bar_geometry_t;

#endif // MANO_GAME_UI_SCRIPT_BAR_CONTROLS_TYPES_H
