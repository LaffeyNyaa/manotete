#ifndef MANO_GAME_NET_RESOURCE_STORE_STATE_H
#define MANO_GAME_NET_RESOURCE_STORE_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// One cache row tracked by the client's content-addressed resource store.
typedef struct mano_resource_entry {
    uint8_t hash[MANO_HASH_SIZE];
    uint32_t size;
    uint32_t owner;
    uint8_t kind;
    bool available;
    bool fetchable;
    char rel[MANO_NET_REL_CAPACITY];
    char path[1024];
    uint32_t incoming_chunks;
    uint32_t incoming_chunk_count;
    uint32_t incoming_bytes;
    uint64_t check_ticks;
    uint32_t check_delay_ms;
} mano_resource_entry_t;

typedef struct mano_resource_entry_list {
    mano_resource_entry_t *items;
    size_t count;
    size_t capacity;
} mano_resource_entry_list_t;

/// @return True when `rel` can only ever resolve to a name inside the cache.
bool mano_is_safe_rel(const char *rel, size_t size);

/// @return Borrowed extension of `rel` including the dot, or empty.
size_t mano_extension_of(const char *rel, size_t size);

/// @return malloc'ed key pairing `owner` with `rel`; caller frees.
char *mano_rel_key(uint32_t owner, const char *rel, size_t rel_size);

/// @return malloc'ed raw-byte key for `hash`; caller frees.
char *mano_digest_key(const uint8_t hash[MANO_HASH_SIZE]);

/// @return True when both digests equal `MANO_HASH_SIZE` bytes.
bool mano_hash_equals(const uint8_t *left, size_t left_size,
                      const uint8_t *right, size_t right_size);

#endif // MANO_GAME_NET_RESOURCE_STORE_STATE_H
