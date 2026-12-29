#ifndef MANO_GAME_RECORDING_RECORDING_TEXT_TYPES_H
#define MANO_GAME_RECORDING_RECORDING_TEXT_TYPES_H

#include <stddef.h>

/// A growable list of owned NUL-terminated texts; `items`, `count` and
/// `capacity` are released with `mano_recording_text_list_destroy`.
typedef struct mano_recording_text_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_recording_text_list_t;

#endif // MANO_GAME_RECORDING_RECORDING_TEXT_TYPES_H
