#ifndef MANO_GAME_NET_BOOT_DIGESTS_TYPES_H
#define MANO_GAME_NET_BOOT_DIGESTS_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/sha256_digest_types.h"

/// One boot-time library file's recorded path and digest.
typedef struct mano_boot_hash_slot {
    char *path;
    bool ok;
    mano_sha256_digest_t digest;
} mano_boot_hash_slot_t;

/// The boot-time path-to-digest index, a plain `{ items, count, capacity }`
/// list the session owns.
typedef struct mano_boot_digests {
    mano_boot_hash_slot_t *items;
    size_t count;
    size_t capacity;
} mano_boot_digests_t;

#endif // MANO_GAME_NET_BOOT_DIGESTS_TYPES_H
