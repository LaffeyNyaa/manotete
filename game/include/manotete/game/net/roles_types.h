#ifndef MANO_GAME_NET_ROLES_TYPES_H
#define MANO_GAME_NET_ROLES_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// A character the local player may claim after connecting. `preview` is a
/// borrowed absolute path so the interface can load it directly; `has_local`
/// says whether this machine owns the character files and can provide them.
typedef struct mano_playable_role {
    char *id;
    char *name;
    uint8_t color[3];
    char *preview;
    uint8_t preview_hash[MANO_HASH_SIZE];
    size_t local_index;
    uint32_t resource_owner;
    bool has_local;
    bool has_preview_hash;
    bool unique;
    bool taken;
} mano_playable_role_t;

/// A growable list of playable roles.
typedef struct mano_playable_role_list {
    mano_playable_role_t *items;
    size_t count;
    size_t capacity;
} mano_playable_role_list_t;

#endif // MANO_GAME_NET_ROLES_TYPES_H
