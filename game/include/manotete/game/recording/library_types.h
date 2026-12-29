#ifndef MANO_GAME_RECORDING_LIBRARY_TYPES_H
#define MANO_GAME_RECORDING_LIBRARY_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/manifest_types.h"
#include "manotete/game/recording/recording_text_types.h"

/// One recording listed by the library; every text is owned by the caller.
typedef struct mano_recording_info {
    char *directory;
    char *name;
    mano_manifest_t meta;
    bool playable;
    char *error;
} mano_recording_info_t;

/// List of listed recordings; a plain `{ items, count, capacity }` struct.
typedef struct mano_recording_info_list {
    mano_recording_info_t *items;
    size_t count;
    size_t capacity;
} mano_recording_info_list_t;

/// The outcome of one finished library operation.
typedef struct mano_library_result {
    bool ready;
    bool ok;
    char *message;
} mano_library_result_t;

/// The kinds of work one library worker lane runs, in queue order.
typedef enum mano_operation_kind {
    MANO_OPERATION_KIND_SCAN = 0,
    MANO_OPERATION_KIND_RENAME,
    MANO_OPERATION_KIND_REMOVE,
    MANO_OPERATION_KIND_IMPORT,
    MANO_OPERATION_KIND_EXPORT,
    MANO_OPERATION_KIND_PRUNE_SHORT,
} mano_operation_kind_t;

#endif // MANO_GAME_RECORDING_LIBRARY_TYPES_H
