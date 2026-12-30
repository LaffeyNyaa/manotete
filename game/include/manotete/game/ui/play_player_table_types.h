#ifndef MANO_GAME_UI_PLAY_PLAYER_TABLE_TYPES_H
#define MANO_GAME_UI_PLAY_PLAYER_TABLE_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/play_layout_types.h"

typedef struct mano_play_player_table_width {
    float row;
    float action;
    bool include_action;
} mano_play_player_table_width_t;

/// One player row's three borrowed text cells.
typedef struct mano_play_player_row_text {
    const char *player;
    const char *character;
    const char *ping;
} mano_play_player_row_text_t;

#endif // MANO_GAME_UI_PLAY_PLAYER_TABLE_TYPES_H
