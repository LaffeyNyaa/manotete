#ifndef MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H
#define MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/platform/archive.h"

/// One `data/` member of an admin snapshot archive.
typedef struct mano_snapshot_member {
    char *rel;
    const uint8_t *bytes;
    size_t bytes_size;
} mano_snapshot_member_t;

typedef struct mano_snapshot_member_list {
    mano_snapshot_member_t *items;
    size_t count;
    size_t capacity;
} mano_snapshot_member_list_t;

/// Everything one scan of an admin snapshot archive collected.
typedef struct mano_snapshot_archive_scan {
    const mano_archive_entry_list_t *entries;
    mano_snapshot_member_list_t data_files;
    char *script_id;
    uint64_t total_bytes;
} mano_snapshot_archive_scan_t;

/// Releases the strings, list and scan state owned by `scan`.
void mano_snapshot_archive_scan_destroy(mano_snapshot_archive_scan_t *scan);

#endif // MANO_GAME_NET_SNAPSHOT_ARCHIVE_LOADER_TYPES_H
