#ifndef MANO_GAME_UI_PLAY_SHARED_TYPES_H
#define MANO_GAME_UI_PLAY_SHARED_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_play_view mano_play_view_t;

typedef struct mano_bot_info mano_bot_info_t;

/// Measurements a centered modal's list and footer depend on.
typedef struct mano_play_modal_layout_input {
    float viewport_height;
    float margin;
    float dialog_overhead;
    float fixed_body;
    float rows_height;
    float header_height;
    float footer_gap;
    float content_y;
    bool clamp_to_viewport;
} mano_play_modal_layout_input_t;

typedef struct mano_play_modal_list_layout {
    float height;
    float list_height;
    float list_y;
    float footer_top;
} mano_play_modal_list_layout_t;

#endif // MANO_GAME_UI_PLAY_SHARED_TYPES_H
