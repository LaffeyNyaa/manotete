#ifndef MANO_GAME_PLAY_LAYERS_TYPES_H
#define MANO_GAME_PLAY_LAYERS_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct mano_play_view mano_play_view_t;

/// What a switchable layer of the play screen is: an option menu, a side
/// panel, or a modal that owns its own close path.
typedef enum mano_play_layer_kind {
    MANO_PLAY_LAYER_MENU = 0,
    MANO_PLAY_LAYER_PANEL,
    MANO_PLAY_LAYER_MODAL,
} mano_play_layer_kind_t;

/// One switchable layer, its index in the play view's layer table and its
/// kind. The table in `layers.c` is the only place a layer is registered, so a
/// new panel, menu or modal reaches every query and close path at once.
typedef struct mano_play_layer_rule {
    size_t index;
    mano_play_layer_kind_t kind;
} mano_play_layer_rule_t;

#endif // MANO_GAME_PLAY_LAYERS_TYPES_H
