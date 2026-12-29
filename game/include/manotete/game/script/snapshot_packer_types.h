#ifndef MANO_GAME_SCRIPT_SNAPSHOT_PACKER_TYPES_H
#define MANO_GAME_SCRIPT_SNAPSHOT_PACKER_TYPES_H

#include <stddef.h>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/script/package_tree_types.h"
#include "manotete/game/script/room_snapshot_types.h"

/// Borrowed references to characters in a library copy, in first-reference
/// order without repeats.
typedef struct mano_character_ref_list {
    const mano_character_t **items;
    size_t count;
    size_t capacity;
} mano_character_ref_list_t;

/// What one snapshot build has accumulated so far: the packed entries, the
/// names already taken and the total byte count.
typedef struct mano_snapshot_writer {
    mano_archive_entry_list_t *entries;
    mano_string_list_t names;
    size_t total;
    mano_room_snapshot_result_t result;
} mano_snapshot_writer_t;

/// Releases every owned member of `list` and its block; NULL is a no-op.
void mano_character_ref_list_destroy(mano_character_ref_list_t *list);

/// Initializes an empty writer.
void mano_snapshot_writer_init(mano_snapshot_writer_t *writer);

/// Releases every owned member of `writer`; NULL is a no-op.
void mano_snapshot_writer_destroy(mano_snapshot_writer_t *writer);

#endif // MANO_GAME_SCRIPT_SNAPSHOT_PACKER_TYPES_H
