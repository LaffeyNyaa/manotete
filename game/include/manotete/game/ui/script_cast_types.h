#ifndef MANO_GAME_UI_SCRIPT_CAST_TYPES_H
#define MANO_GAME_UI_SCRIPT_CAST_TYPES_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// One character a script editor's dropdown offers: the id a change stores
/// and the name it shows.
typedef struct mano_script_character_choice {
    char *id;
    char *name;
} mano_script_character_choice_t;

/// The cast choices one editor's dropdown lists.
typedef struct mano_script_character_choice_list {
    mano_script_character_choice_t *items;
    size_t count;
    size_t capacity;
} mano_script_character_choice_list_t;

#endif // MANO_GAME_UI_SCRIPT_CAST_TYPES_H
