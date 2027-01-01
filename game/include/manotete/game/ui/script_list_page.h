#ifndef MANO_GAME_UI_SCRIPT_LIST_PAGE_H
#define MANO_GAME_UI_SCRIPT_LIST_PAGE_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/widget_common.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_script_state mano_script_state_t;

#define MANO_SCRIPT_LIST_PANEL_GAP 16.0F
#define MANO_SCRIPT_LIST_ACTIONS_GAP 12.0F
#define MANO_SCRIPT_LIST_ACTIONS_HEIGHT 34.0F
#define MANO_SCRIPT_LIST_ACTION_GAP 8.0F
#define MANO_SCRIPT_LIST_ROW_HEIGHT 34.0F
#define MANO_SCRIPT_LIST_ROW_GAP 6.0F
#define MANO_SCRIPT_LIST_PANEL_PADDING 16.0F
#define MANO_SCRIPT_LIST_EMPTY_LINE 30.0F
#define MANO_SCRIPT_LIST_ROW_TEXT_PADDING 13.0F

/// Clamps the editor's selection back into the library after a delete.
void mano_script_list_page_clamp_selection(const mano_game_t *game);

/// Copies the selected script under the next free numbered name and selects it.
void mano_script_list_page_duplicate_script(const mano_game_t *game);

/// Opens the selected script in the editor.
void mano_script_list_page_open_script(const mano_game_t *game);

/// Draws the seven actions in one equal-width band at the page's bottom.
void mano_script_list_page_draw_actions(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        const mano_script_state_t *state);

/// Paints one script row and reports whether it was pressed.
bool mano_script_list_page_draw_script_row(const mano_frame_t *frame,
                                           mano_widget_id_t id, mano_rect_t box,
                                           const char *text, bool selected);

#endif // MANO_GAME_UI_SCRIPT_LIST_PAGE_H
