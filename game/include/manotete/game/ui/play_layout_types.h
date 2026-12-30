#ifndef MANO_GAME_UI_PLAY_LAYOUT_TYPES_H
#define MANO_GAME_UI_PLAY_LAYOUT_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/types.h"
#include "manotete/game/play/driver.h"

/// The bots windows share one body layout: both start below the title bar's
/// divider and keep the same footer gap, so their frames line up.
#define MANO_BOTS_PANE_GAP 16.0F
#define MANO_BOTS_ROW_GAP 4.0F
#define MANO_BOTS_FOOTER_GAP 16.0F
#define MANO_BOTS_WINDOW_TOP_GAP 14.0F
#define MANO_BOTS_LIST_PADDING 12.0F

/// Borrowed labels and their column widths of one player table.
typedef struct mano_play_table_columns {
    const char *const *labels;
    const float *widths;
    size_t count;
    int left_count;
} mano_play_table_columns_t;

/// Where a play panel draws, below the page header.
typedef struct mano_bots_body_boxes {
    mano_rect_t list;
    float buttons_y;
    mano_rect_t pane;
} mano_bots_body_boxes_t;

/// Geometry of the dialog box's bottom input row.
typedef struct mano_play_chat_row {
    mano_rect_t input;
    mano_rect_t preset;
    mano_rect_t tone;
    mano_rect_t expression;
    mano_rect_t send;
    float width;
    float preset_width;
    float tone_width;
    float expression_width;
    float send_width;
    float height;
    float preset_text;
    float preset_label;
    float tone_text;
    float tone_label;
    float expression_text;
    float expression_label;
    float send_text;
    float send_label;
    bool wrapped;
} mano_play_chat_row_t;

/// Which optional switches the room can offer the local player.
typedef struct mano_play_chat_row_controls {
    bool tone;
    bool preset;
} mano_play_chat_row_controls_t;

/// Measured widths of the chat row's switches.
typedef struct mano_play_chat_row_widths {
    float preset;
    float tone;
    float expression;
    float send;
    bool wrapped;
} mano_play_chat_row_widths_t;

/// One measured label plus its tight and expanded width.
typedef struct mano_play_chat_switch_measure {
    float width;
    float tight;
    float text;
} mano_play_chat_switch_measure_t;

/// Measurements of the whole chat row before it is placed.
typedef struct mano_play_chat_row_measure {
    mano_play_chat_switch_measure_t preset;
    mano_play_chat_switch_measure_t tone;
    mano_play_chat_switch_measure_t expression;
    mano_play_chat_switch_measure_t send;
    bool has_tone;
    bool has_preset;
} mano_play_chat_row_measure_t;

/// Colors and widths one history panel paints under.
typedef struct mano_play_history_paint {
    const mano_play_driver_t *driver;
    float opacity;
    float text_width;
    float column_width;
    float play_width;
    const char *play_label;
    const char *stop_label;
    mano_text_style_t body_style;
    mano_text_style_t distant_style;
    mano_text_style_t small_style;
} mano_play_history_paint_t;

/// Which rows the play HUD's action group occupies.
typedef struct mano_play_hud_action_rows {
    int row[7];
    int count;
} mano_play_hud_action_rows_t;

/// Which play panels and menus are open on this frame.
typedef struct mano_play_panel_flags {
    bool login;
    bool kick;
    bool broadcast;
    bool bots;
    bool bots_add;
    bool script;
    bool script_add;
    bool script_delete;
    bool items;
    bool items_editor;
    bool items_remove;
    bool backpack;
    bool backpack_give;
} mano_play_panel_flags_t;

/// Boxes of the two panes of the play-script window.
typedef struct mano_play_script_window_boxes {
    mano_rect_t list_box;
    mano_rect_t pane;
    mano_rect_t footer;
    float buttons_y;
} mano_play_script_window_boxes_t;

/// Offset and stride of one scrolling list.
typedef struct mano_play_scroll_geometry {
    float offset;
    float stride;
    float content;
} mano_play_scroll_geometry_t;

/// Where the script details pane starts and how faded it is.
typedef struct mano_play_details_lines {
    float top;
    float opacity;
} mano_play_details_lines_t;

/// Shared width, offset and opacity of one admin column.
typedef struct mano_play_admin_column_metrics {
    float column_width;
    float offset;
    float opacity;
} mano_play_admin_column_metrics_t;

#endif // MANO_GAME_UI_PLAY_LAYOUT_TYPES_H
