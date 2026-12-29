#ifndef MANO_GAME_UI_SCRIPT_BAR_CONTROLS_H
#define MANO_GAME_UI_SCRIPT_BAR_CONTROLS_H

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

/// Measures the horizontal layout of one script edit bar row.
mano_script_bar_row_layout_t mano_script_bar_controls_measure_bar_row(
    mano_frame_t *frame, const mano_text_style_t *readout_style,
    const char *readout, size_t readout_size);

/// Moves the selection one scene or line backwards without changing the text.
void mano_script_bar_controls_apply_nav_prev(mano_game_t *game,
                                             mano_script_state_t *state,
                                             bool scene_row);

/// Moves the selection one scene or line forwards without changing the text.
void mano_script_bar_controls_apply_nav_next(mano_game_t *game,
                                             mano_script_state_t *state,
                                             bool scene_row);

/// Draws the operation buttons and the forward navigation arrow of one row.
void mano_script_bar_controls_draw_bar_ops(
    mano_game_t *game, mano_frame_t *frame, mano_script_state_t *state,
    float alpha, float y, bool scene_row,
    const mano_script_bar_row_layout_t *layout,
    const char *const labels[MANO_SCRIPT_BAR_OPS],
    const size_t label_sizes[MANO_SCRIPT_BAR_OPS],
    const bool enabled[MANO_SCRIPT_BAR_OPS]);

/// Measures the top bar buttons and saved readout.
mano_script_top_bar_layout_t mano_script_bar_controls_measure_top_bar(
    mano_frame_t *frame, mano_game_t *game, const mano_script_state_t *state,
    mano_script_top_bar_geometry_t geometry);

/// Draws preview, export and stop buttons in the top bar.
void mano_script_bar_controls_draw_top_buttons(
    mano_game_t *game, mano_frame_t *frame, float alpha,
    const mano_script_top_bar_layout_t *layout);

/// Draws the back button and title, writing the title's right edge to
/// `right_edge`.
void mano_script_bar_controls_draw_back_and_title(mano_game_t *game,
                                                  mano_frame_t *frame,
                                                  float alpha,
                                                  float *right_edge);

/// Draws the navigation arrow, readout and operation buttons of one bar row.
void mano_script_bar_controls_draw_bar_row(mano_game_t *game,
                                           mano_frame_t *frame,
                                           mano_script_state_t *state,
                                           float alpha, float y,
                                           bool scene_row);

#endif // MANO_GAME_UI_SCRIPT_BAR_CONTROLS_H
