#ifndef MANO_GAME_SCRIPT_ROOM_SNAPSHOT_TYPES_H
#define MANO_GAME_SCRIPT_ROOM_SNAPSHOT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"

/// One file a snapshot has to carry: a store-relative path and whether the
/// host's publishing rules require it. `rel` is owned.
typedef struct mano_room_snapshot_file {
    char *rel;
    bool required;
} mano_room_snapshot_file_t;

/// A growable list of owned snapshot file plans.
typedef struct mano_room_snapshot_file_list {
    mano_room_snapshot_file_t *items;
    size_t count;
    size_t capacity;
} mano_room_snapshot_file_list_t;

/// Why a snapshot could not be built; the caller maps each value to one
/// localized, non-fatal feedback line.
typedef enum mano_room_snapshot_status {
    MANO_ROOM_SNAPSHOT_OK = 0,
    MANO_ROOM_SNAPSHOT_SCRIPT_MISSING,
    MANO_ROOM_SNAPSHOT_FILE_MISSING,
    MANO_ROOM_SNAPSHOT_FILE_TOO_LARGE,
    MANO_ROOM_SNAPSHOT_TOO_MANY_FILES,
    MANO_ROOM_SNAPSHOT_TOTAL_TOO_LARGE,
    MANO_ROOM_SNAPSHOT_WRITE_FAILED,
    MANO_ROOM_SNAPSHOT_FAILED,
} mano_room_snapshot_status_t;

/// The outcome of one snapshot build; `detail` names the file or script behind
/// a failure and is owned, NULL on success.
typedef struct mano_room_snapshot_result {
    mano_room_snapshot_status_t status;
    char *detail;
} mano_room_snapshot_result_t;

/// A copy of the library state a snapshot reads, taken on the main thread so
/// the background builder never touches the live store. All strings and list
/// entries are owned.
typedef struct mano_room_snapshot_source {
    char *user_dir;
    mano_character_list_t characters;
    mano_map_list_t maps;
    mano_script_list_t scripts;
} mano_room_snapshot_source_t;

/// Releases every owned member of `file`; NULL is a no-op.
void mano_room_snapshot_file_destroy(mano_room_snapshot_file_t *file);

/// Releases every owned member of `list` and its block; NULL is a no-op.
void mano_room_snapshot_file_list_destroy(mano_room_snapshot_file_list_t *list);

/// Releases `result->detail`; NULL is a no-op.
void mano_room_snapshot_result_destroy(mano_room_snapshot_result_t *result);

/// Releases every owned member of `source`; NULL is a no-op.
void mano_room_snapshot_source_destroy(mano_room_snapshot_source_t *source);

#endif // MANO_GAME_SCRIPT_ROOM_SNAPSHOT_TYPES_H
