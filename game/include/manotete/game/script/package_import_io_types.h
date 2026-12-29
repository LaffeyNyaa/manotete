#ifndef MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_TYPES_H
#define MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/script/package_parts.h"

/// One staged file: the store-relative path it lands at and the bytes it
/// carries. All buffers are owned.
typedef struct mano_package_payload {
    char *path;
    uint8_t *data;
    size_t size;
} mano_package_payload_t;

/// A growable list of owned payloads.
typedef struct mano_package_payload_list {
    mano_package_payload_t *items;
    size_t count;
    size_t capacity;
} mano_package_payload_list_t;

/// The sub-objects a script package manifest is built from. All three JSON
/// nodes are owned and NULL when absent.
typedef struct mano_manifest_parts {
    int version;
    mano_json_t *script;
    mano_json_t *map;
    mano_json_t *assets;
} mano_manifest_parts_t;

/// The map id the script was packaged with and the map name the package wants
/// the import to move it to; both are NULL when the manifest omits them.
typedef struct mano_imported_map_ids {
    char *old_id;
    char *new_id;
} mano_imported_map_ids_t;

/// The rollback record of one import commit.
typedef struct mano_pending_write_list {
    mano_pending_write_t *items;
    size_t count;
    size_t capacity;
} mano_pending_write_list_t;

/// Releases every owned member of `payload`; NULL is a no-op.
void mano_package_payload_destroy(mano_package_payload_t *payload);

/// Releases every owned member of `list` and its block; NULL is a no-op.
void mano_package_payload_list_destroy(mano_package_payload_list_t *list);

/// Releases the JSON nodes of `parts`; NULL is a no-op.
void mano_manifest_parts_destroy(mano_manifest_parts_t *parts);

/// Releases the owned ids of `ids`; NULL is a no-op.
void mano_imported_map_ids_destroy(mano_imported_map_ids_t *ids);

/// Releases every owned member of `list` and its block; NULL is a no-op.
void mano_pending_write_list_destroy(mano_pending_write_list_t *list);

#endif // MANO_GAME_SCRIPT_PACKAGE_IMPORT_IO_TYPES_H
