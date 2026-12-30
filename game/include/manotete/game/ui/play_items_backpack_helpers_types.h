#ifndef MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_TYPES_H
#define MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_TYPES_H

#include <stdbool.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_game mano_game_t;

typedef struct mano_play_player mano_play_player_t;

typedef struct mano_play_driver mano_play_driver_t;

typedef struct mano_item_definition mano_item_definition_t;

/// One item picture and its width/height ratio.
typedef struct mano_play_items_picture {
    mano_texture_id_t texture;
    float aspect;
} mano_play_items_picture_t;

/// Look of one selectable backpack thumbnail.
typedef struct mano_play_items_thumb_look {
    bool selected;
    bool enabled;
    float opacity;
} mano_play_items_thumb_look_t;

#endif // MANO_GAME_UI_PLAY_ITEMS_BACKPACK_HELPERS_TYPES_H
