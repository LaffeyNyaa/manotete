#ifndef MANO_GAME_UI_PLAY_PLAYER_TABLE_H
#define MANO_GAME_UI_PLAY_PLAYER_TABLE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/play_layout.h"

/// The table's row metrics; the kick window draws the same table as the server
/// panel.
#define MANO_PLAY_TABLE_GAP 16.0F
#define MANO_PLAY_TABLE_ROW_HEIGHT 30.0F

typedef struct mano_play_player_table_width {
    float row;
    float action;
    bool include_action;
} mano_play_player_table_width_t;

/// The four column widths of a player table.
float *mano_play_player_table_columns(mano_play_player_table_width_t width,
                                      float out[4]);

/// One player row's three borrowed text cells.
typedef struct mano_play_player_row_text {
    const char *player;
    const char *character;
    const char *ping;
} mano_play_player_row_text_t;

/// Formats a player's ping into `buffer`, borrowed from it.
const char *mano_play_player_table_ping_text(uint32_t ping, char *buffer,
                                             size_t capacity);

/// Draws a table's head row over the same column widths its body rows use.
void mano_play_player_table_draw_head(mano_frame_t *frame, mano_rect_t row,
                                      mano_play_table_columns_t columns,
                                      float opacity);

/// Draws the player, character and ping cells of one row.
void mano_play_player_table_draw_row(mano_frame_t *frame, mano_rect_t row,
                                     const float widths[4],
                                     mano_play_player_row_text_t text,
                                     float opacity);

#endif // MANO_GAME_UI_PLAY_PLAYER_TABLE_H
