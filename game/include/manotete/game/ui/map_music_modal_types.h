#ifndef MANO_GAME_UI_MAP_MUSIC_MODAL_TYPES_H
#define MANO_GAME_UI_MAP_MUSIC_MODAL_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

/// Boxes of the controls inside one music row.
typedef struct mano_map_music_row_boxes {
    float global_x;
    float preview_x;
    float delete_x;
    mano_rect_t global_box;
    mano_rect_t preview_box;
    mano_rect_t delete_box;
} mano_map_music_row_boxes_t;

/// Measured shell and list geometry of the music modal.
typedef struct mano_map_music_modal_layout {
    float rows_height;
    float chrome;
    float shell_height;
    float list_height;
    mano_rect_t list_box;
    float rows_width;
    mano_rect_t add_box;
} mano_map_music_modal_layout_t;

#endif // MANO_GAME_UI_MAP_MUSIC_MODAL_TYPES_H
