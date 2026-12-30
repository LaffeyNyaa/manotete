#ifndef MANO_GAME_UI_PLAY_NOTICE_STACK_TYPES_H
#define MANO_GAME_UI_PLAY_NOTICE_STACK_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/play_view_types.h"

/// A notice's box, measured before any of them is placed.
typedef struct mano_play_notice_measure {
    float inner_width;
    float text_height;
    float box_width;
    float box_height;
} mano_play_notice_measure_t;

typedef struct mano_play_notice_measure_list {
    mano_play_notice_measure_t *items;
    size_t count;
    size_t capacity;
} mano_play_notice_measure_list_t;

#endif // MANO_GAME_UI_PLAY_NOTICE_STACK_TYPES_H
