#ifndef MANO_GAME_NET_RESOURCE_MANIFEST_TYPES_H
#define MANO_GAME_NET_RESOURCE_MANIFEST_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// One resource a package carries: its wire kind and relative path.
typedef struct mano_manifest_file {
    uint8_t kind;
    char *rel;
} mano_manifest_file_t;

typedef struct mano_manifest_file_list {
    mano_manifest_file_t *items;
    size_t count;
    size_t capacity;
} mano_manifest_file_list_t;

/// Releases the owned paths and list block of `files`.
void mano_manifest_file_list_destroy(mano_manifest_file_list_t *files);

#endif // MANO_GAME_NET_RESOURCE_MANIFEST_TYPES_H
