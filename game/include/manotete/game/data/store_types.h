#ifndef MANO_GAME_DATA_STORE_TYPES_H
#define MANO_GAME_DATA_STORE_TYPES_H

#include <stddef.h>

#include "manotete/game/data/model_types.h"

/// The characters one store keeps, in library order.
typedef struct mano_character_list {
    mano_character_t *items;
    size_t count;
    size_t capacity;
} mano_character_list_t;

/// The maps one store keeps, in library order.
typedef struct mano_map_list {
    mano_map_t *items;
    size_t count;
    size_t capacity;
} mano_map_list_t;

/// The owned id renames one startup migration applied. Release every pair with
/// `mano_id_pair_destroy` and the block with `free`.
typedef struct mano_id_pair_list {
    mano_id_pair_t *items;
    size_t count;
    size_t capacity;
} mano_id_pair_list_t;

/// The folder renames a startup migration applied to character folders.
typedef struct mano_startup_renames {
    mano_id_pair_list_t characters;
} mano_startup_renames_t;

#endif // MANO_GAME_DATA_STORE_TYPES_H
