#ifndef MANO_GAME_CORE_TEXT_LIST_TYPES_H
#define MANO_GAME_CORE_TEXT_LIST_TYPES_H

#include <stddef.h>

/// A growable list of owned NUL-terminated text blocks, declared where used.
typedef struct mano_text_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_text_list_t;

#endif // MANO_GAME_CORE_TEXT_LIST_TYPES_H
