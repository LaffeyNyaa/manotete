#ifndef MANO_GAME_UI_SCRIPT_EDIT_PANELS_H
#define MANO_GAME_UI_SCRIPT_EDIT_PANELS_H

#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/script_edit_panel_sync.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;

#define MANO_SCRIPT_EDIT_ACTOR_ROWS 4U
#define MANO_SCRIPT_EDIT_ACTOR_FIELDS 3U

#define MANO_SCRIPT_EDIT_PANEL_PADDING_X 16.0F
#define MANO_SCRIPT_EDIT_PANEL_PADDING_Y 14.0F
#define MANO_SCRIPT_EDIT_SECTION_MARGIN_TOP 10.0F
#define MANO_SCRIPT_EDIT_SECTION_HEIGHT 26.0F
#define MANO_SCRIPT_EDIT_SECTION_LINE_HEIGHT 24.0F
#define MANO_SCRIPT_EDIT_SECTION_GLYPH_OFFSET 3.0F
#define MANO_SCRIPT_EDIT_SECTION_MARGIN_BOTTOM 8.0F

#define MANO_SCRIPT_EDIT_LEFT_SCROLL_NAME "script-left-scroll"
#define MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME "script-right-scroll"

/// The chrome regions of the editor, in dp.
mano_rect_t mano_script_edit_editor_top_bar(const mano_frame_t *frame);

mano_rect_t mano_script_edit_editor_bars(const mano_frame_t *frame);
mano_rect_t mano_script_edit_editor_left_column(const mano_frame_t *frame);
mano_rect_t mano_script_edit_editor_right_column(const mano_frame_t *frame);
mano_rect_t mano_script_edit_editor_stage(const mano_frame_t *frame);

/// Closes every dropdown except `keep`; returns true when any closed.
bool mano_script_edit_close_dropdowns(const mano_script_state_t *state,
                                      const bool *keep);

/// Returns both side columns to the top of their content.
void mano_script_edit_reset_column_scroll(const mano_script_state_t *state,
                                          const mano_frame_t *frame);

/// Draws the chrome around the stage, fading it in and out with the pointer.
void mano_script_edit_draw_panels(const mano_game_t *game,
                                  const mano_script_state_t *state,
                                  const mano_frame_t *frame);

#endif // MANO_GAME_UI_SCRIPT_EDIT_PANELS_H
