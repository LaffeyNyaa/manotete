#ifndef MANO_GAME_UI_SERVER_LIST_PAGE_H
#define MANO_GAME_UI_SERVER_LIST_PAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/server_rows.h"
#include "manotete/game/ui/state_join.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;

#define MANO_SERVER_LIST_PANEL_GAP 12.0F
#define MANO_SERVER_LIST_PADDING 16.0F
#define MANO_SERVER_LIST_TOOLBAR_HEIGHT 40.0F
#define MANO_SERVER_LIST_TOOLBAR_GAP 12.0F
#define MANO_SERVER_LIST_ACTION_GAP 8.0F
#define MANO_SERVER_LIST_ROW_HEIGHT 56.0F
#define MANO_SERVER_LIST_ROW_GAP 6.0F
#define MANO_SERVER_LIST_ROW_PADDING 13.0F
#define MANO_SERVER_LIST_ROW_PADDING_Y 8.0F
#define MANO_SERVER_LIST_NAME_HEIGHT 22.0F
#define MANO_SERVER_LIST_DETAIL_GAP 2.0F
#define MANO_SERVER_LIST_DETAIL_HEIGHT 18.0F
#define MANO_SERVER_LIST_LATENCY_WIDTH 130.0F
#define MANO_SERVER_LIST_PLAYERS_WIDTH 72.0F
#define MANO_SERVER_LIST_COLUMN_GAP 8.0F
#define MANO_SERVER_LIST_EMPTY_LINE 30.0F
#define MANO_SERVER_LIST_MESSAGE_LINE 22.0F
#define MANO_SERVER_LIST_MESSAGE_GAP 10.0F
#define MANO_SERVER_LIST_DOUBLE_CLICK_WINDOW 0.35F

/// Re-probes every saved server from the current settings.
void mano_server_list_page_refresh(const mano_game_t *game);

/// Clears the address field and opens the add dialog.
void mano_server_list_page_open_add_dialog(mano_join_state_t *view);

/// Opens the confirmation that deletes the selected server.
void mano_server_list_page_open_delete_dialog(const mano_game_t *game,
                                              mano_join_state_t *view);

/// Joins the selected server unless its protocol is incompatible.
void mano_server_list_page_join_selected(const mano_game_t *game,
                                         const mano_join_state_t *view);

/// Draws the four toolbar actions in one equal-width band above the list.
void mano_server_list_page_draw_toolbar(const mano_game_t *game,
                                        mano_rect_t area, float opacity,
                                        bool interactive);

/// Paints one server row and reports whether it was pressed.
bool mano_server_list_page_row_pressed(const mano_frame_t *frame,
                                       mano_widget_id_t id, mano_rect_t box,
                                       const mano_server_row_labels_t *labels,
                                       bool selected, bool incompatible,
                                       float opacity);

/// Removes the saved server at `index` and saves the settings.
void mano_server_list_page_remove_server(const mano_game_t *game, size_t index);

#endif // MANO_GAME_UI_SERVER_LIST_PAGE_H
