#include "manotete/game/net/resource_store.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_store_types.h"
#include "manotete/game/net/server_limits.h"

#define MANO_RESOURCE_STORE_LIMIT 4096U

struct mano_resource_store {
    char *user_dir;
    mano_resource_entry_list_t entries;
    uint32_t *check_queue;
    size_t check_count;
    size_t check_capacity;
    uint64_t total_bytes;
    uint64_t available_bytes;
    uint64_t received_bytes;
};

static void mano_store_recompute(mano_resource_store_t *store) {
    uint64_t total = 0ULL;
    uint64_t available = 0ULL;
    uint64_t received = 0ULL;

    for (size_t index = 0U; index < store->entries.count; ++index) {
        const mano_resource_entry_t *entry = &store->entries.items[index];
        total += entry->size;

        if (entry->available) {
            available += entry->size;
        }

        received += entry->incoming_bytes;
    }

    store->total_bytes = total;
    store->available_bytes = available;
    store->received_bytes = received;
}

mano_resource_store_t *mano_resource_store_create(const char *user_dir,
                                                  size_t user_dir_size) {
    mano_resource_store_t *store = calloc(1U, sizeof(*store));

    if (store == NULL) {
        return NULL;
    }

    store->user_dir = mano_net_str_dup(user_dir, user_dir_size);
    return store;
}

void mano_resource_store_destroy(mano_resource_store_t *store) {
    if (store == NULL) {
        return;
    }

    free(store->user_dir);
    MANO_NET_LIST_DESTROY(&store->entries);
    free(store->check_queue);
    free(store);
}

int mano_resource_store_add(mano_resource_store_t *store,
                            const uint8_t hash[MANO_HASH_SIZE], uint32_t size,
                            uint8_t kind, uint32_t owner, const char *rel,
                            size_t rel_size) {
    if (store == NULL || hash == NULL || rel == NULL ||
        !mano_is_safe_rel(rel, rel_size)) {
        return -1;
    }

    int existing = mano_resource_store_find(store, owner, rel, rel_size);

    if (existing >= 0) {
        return existing;
    }

    if (store->entries.count >= MANO_RESOURCE_STORE_LIMIT) {
        return -1;
    }

    MANO_NET_LIST_PUSH(&store->entries, (mano_resource_entry_t){0});

    if (store->entries.count > (size_t)INT32_MAX) {
        --store->entries.count;
        return -1;
    }

    const int index = (int)(store->entries.count - 1U);
    mano_resource_entry_t *entry = &store->entries.items[(size_t)index];
    memcpy(entry->hash, hash, MANO_HASH_SIZE);
    entry->size = size;
    entry->kind = kind;
    entry->owner = owner;

    memcpy(entry->rel, rel,
           rel_size < sizeof(entry->rel) - 1U ? rel_size
                                              : sizeof(entry->rel) - 1U);

    mano_store_recompute(store);
    return index;
}

int mano_resource_store_find(const mano_resource_store_t *store, uint32_t owner,
                             const char *rel, size_t rel_size) {
    if (store == NULL || rel == NULL) {
        return -1;
    }

    for (size_t index = 0U; index < store->entries.count; ++index) {
        const mano_resource_entry_t *entry = &store->entries.items[index];

        if (entry->owner == owner &&
            mano_net_text_equal(entry->rel, strlen(entry->rel), rel,
                                rel_size)) {
            return (int)index;
        }
    }

    return -1;
}

int mano_resource_store_find_hash(const mano_resource_store_t *store,
                                  const uint8_t hash[MANO_HASH_SIZE]) {
    if (store == NULL || hash == NULL) {
        return -1;
    }

    for (size_t index = 0U; index < store->entries.count; ++index) {
        if (mano_net_hash_equal(store->entries.items[index].hash, hash) ==
            MANO_OK) {
            return (int)index;
        }
    }

    return -1;
}

const mano_resource_entry_t *
mano_resource_store_at(const mano_resource_store_t *store, size_t index) {
    return store != NULL && index < store->entries.count
               ? &store->entries.items[index]
               : NULL;
}

mano_resource_entry_t *mano_resource_store_at_mut(mano_resource_store_t *store,
                                                  size_t index) {
    return store != NULL && index < store->entries.count
               ? &store->entries.items[index]
               : NULL;
}

const mano_resource_entry_list_t *
mano_resource_store_entries(const mano_resource_store_t *store) {
    return store != NULL ? &store->entries : NULL;
}

char *mano_resource_store_cache_file(const mano_resource_store_t *store,
                                     const uint8_t hash[MANO_HASH_SIZE],
                                     const char *rel, size_t rel_size) {
    if (store == NULL || store->user_dir == NULL || hash == NULL ||
        rel == NULL || !mano_is_safe_rel(rel, rel_size)) {
        return NULL;
    }

    const size_t dir_size = strlen(store->user_dir);
    const size_t ext_size = mano_extension_of(rel, rel_size);
    char hex[MANO_HASH_HEX_SIZE];
    const char *digits = "0123456789abcdef";

    for (size_t index = 0U; index < MANO_HASH_SIZE; ++index) {
        hex[index * 2U] = digits[hash[index] >> 4U];
        hex[index * 2U + 1U] = digits[hash[index] & 0x0FU];
    }

    hex[MANO_HASH_SIZE * 2U] = '\0';

    const size_t total = dir_size + 1U + 2U + MANO_HASH_SIZE * 2U +
                         (MANO_HASH_SIZE * 2U + 1U) + ext_size + 1U;

    char *path = malloc(total);

    if (path == NULL) {
        return NULL;
    }

    snprintf(path, total, "%s/%02x/%s%s", store->user_dir,
             (unsigned)(hash[0] & 0xFFU), hex,
             ext_size != 0U ? rel + rel_size - ext_size : "");

    return path;
}

mano_status_t mano_resource_store_cache_hit(mano_resource_store_t *store,
                                            const uint8_t hash[MANO_HASH_SIZE],
                                            const char *rel, size_t rel_size,
                                            uint32_t size) {
    if (store == NULL || hash == NULL || rel == NULL) {
        return MANO_ERR_INVALID;
    }

    char *path = mano_resource_store_cache_file(store, hash, rel, rel_size);

    if (path == NULL) {
        return MANO_ERR_INVALID;
    }

    uint64_t file_size = 0ULL;

    const bool exists =
        mano_file_io_size(path, strlen(path), &file_size) == MANO_OK &&
        file_size == (uint64_t)size;

    if (!exists) {
        free(path);
        return MANO_ERR_INVALID;
    }

    mano_sha256_digest_t digest;

    const bool matched = mano_sha256_hash_file(path, &digest) == MANO_OK &&
                         memcmp(digest.bytes, hash, MANO_HASH_SIZE) == 0;

    if (matched) {
        const int index = mano_resource_store_find_hash(store, hash);

        if (index >= 0) {
            mano_resource_entry_t *entry = &store->entries.items[(size_t)index];
            entry->available = true;
            entry->fetchable = true;

            memcpy(entry->path, path,
                   strlen(path) < sizeof(entry->path) - 1U
                       ? strlen(path)
                       : sizeof(entry->path) - 1U);

            mano_store_recompute(store);
        }
    }

    free(path);
    if (matched) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

void mano_resource_store_pump(mano_resource_store_t *store) {
    if (store == NULL) {
        return;
    }

    for (size_t index = 0U; index < store->entries.count; ++index) {
        mano_resource_entry_t *entry = &store->entries.items[index];

        if (entry->available || entry->path[0] == '\0') {
            continue;
        }

        const uint64_t now = mano_net_ticks();

        if (entry->check_ticks != 0ULL &&
            now - entry->check_ticks < entry->check_delay_ms) {
            continue;
        }

        entry->check_ticks = now;
        entry->check_delay_ms = MANO_SERVER_RESOURCE_CHECK_INTERVAL_MS;

        uint64_t size = 0ULL;

        if (mano_file_io_size(entry->path, strlen(entry->path), &size) !=
                MANO_OK ||
            size != (uint64_t)entry->size) {
            continue;
        }

        mano_sha256_digest_t digest;

        if (mano_sha256_hash_file(entry->path, &digest) == MANO_OK &&
            memcmp(digest.bytes, entry->hash, MANO_HASH_SIZE) == 0) {
            entry->available = true;
            entry->fetchable = true;
            mano_store_recompute(store);
        }
    }
}

void mano_resource_store_note_verified(mano_resource_store_t *store,
                                       const uint8_t hash[MANO_HASH_SIZE],
                                       const char *rel, size_t rel_size,
                                       uint32_t size) {
    if (store == NULL || hash == NULL) {
        return;
    }

    int index = mano_resource_store_find_hash(store, hash);

    if (index < 0 && rel != NULL) {
        index =
            mano_resource_store_add(store, hash, size, 0U, 0U, rel, rel_size);
    }

    if (index < 0) {
        return;
    }

    mano_resource_entry_t *entry = &store->entries.items[(size_t)index];
    entry->available = true;
    entry->fetchable = true;
    entry->check_ticks = mano_net_ticks();
    mano_store_recompute(store);
}

char *mano_resource_store_store_verified(mano_resource_store_t *store,
                                         const uint8_t hash[MANO_HASH_SIZE],
                                         const char *rel, size_t rel_size,
                                         const uint8_t *bytes, size_t size) {
    if (store == NULL || hash == NULL || bytes == NULL || rel == NULL) {
        return NULL;
    }

    const mano_sha256_digest_t digest = mano_sha256_hash(bytes, size);

    if (memcmp(digest.bytes, hash, MANO_HASH_SIZE) != 0 || size > UINT32_MAX) {
        return NULL;
    }

    char *path = mano_resource_store_cache_file(store, hash, rel, rel_size);

    if (path == NULL) {
        return NULL;
    }

    const char *slash = strrchr(path, '/');

    if (slash != NULL) {
        char *dir = mano_net_str_dup(path, (size_t)(slash - path));
        (void)mano_file_io_make_dir(dir, strlen(dir));
        free(dir);
    }

    if (mano_file_io_write(path, strlen(path), bytes, size) != MANO_OK) {
        free(path);
        return NULL;
    }

    const int index = mano_resource_store_find_hash(store, hash);

    if (index >= 0) {
        mano_resource_entry_t *entry = &store->entries.items[(size_t)index];
        entry->available = true;
        entry->fetchable = true;
        entry->incoming_bytes = 0U;

        memcpy(entry->path, path,
               strlen(path) < sizeof(entry->path) - 1U
                   ? strlen(path)
                   : sizeof(entry->path) - 1U);

        mano_store_recompute(store);
    }

    return path;
}

mano_status_t mano_resource_store_checking(const mano_resource_store_t *store) {
    if (store == NULL) {
        return MANO_ERR_INVALID;
    }

    for (size_t index = 0U; index < store->entries.count; ++index) {
        const mano_resource_entry_t *entry = &store->entries.items[index];

        if (!entry->available && entry->path[0] != '\0') {
            return MANO_OK;
        }
    }

    return MANO_ERR_INVALID;
}

bool mano_resource_store_cache_check_pending(const mano_resource_store_t *store,
                                             const uint8_t hash[MANO_HASH_SIZE],
                                             const char *rel, size_t rel_size) {
    const int index = mano_resource_store_find_hash(store, hash);

    if (index < 0) {
        return false;
    }

    const mano_resource_entry_t *entry = &store->entries.items[(size_t)index];

    return !entry->available && entry->path[0] != '\0' &&
           (rel == NULL ||
            mano_net_text_equal(entry->rel, strlen(entry->rel), rel, rel_size));
}

void mano_resource_store_set_path(mano_resource_store_t *store, int index,
                                  const char *path, size_t path_size) {
    mano_resource_entry_t *entry =
        store != NULL && index >= 0
            ? mano_resource_store_at_mut(store, (size_t)index)
            : NULL;

    if (entry == NULL || path == NULL) {
        return;
    }

    memcpy(entry->path, path,
           path_size < sizeof(entry->path) - 1U ? path_size
                                                : sizeof(entry->path) - 1U);

    entry->check_ticks = 0ULL;
}

void mano_resource_store_remove_owner(mano_resource_store_t *store,
                                      uint32_t owner) {
    if (store == NULL) {
        return;
    }

    for (size_t index = 0U; index < store->entries.count;) {
        if (store->entries.items[index].owner == owner) {
            MANO_NET_LIST_REMOVE_AT(&store->entries, index);
        } else {
            ++index;
        }
    }

    mano_store_recompute(store);
}

void mano_resource_store_clear(mano_resource_store_t *store) {
    if (store == NULL) {
        return;
    }

    MANO_NET_LIST_RESET(&store->entries);
    store->check_count = 0U;
    mano_store_recompute(store);
}

void mano_resource_store_refresh(mano_resource_store_t *store) {
    if (store != NULL) {
        mano_store_recompute(store);
    }
}

uint32_t mano_resource_store_missing_count(const mano_resource_store_t *store) {
    if (store == NULL) {
        return 0U;
    }

    uint32_t missing = 0U;

    for (size_t index = 0U; index < store->entries.count; ++index) {
        if (!store->entries.items[index].available) {
            ++missing;
        }
    }

    return missing;
}

uint64_t mano_resource_store_total_bytes(const mano_resource_store_t *store) {
    return store != NULL ? store->total_bytes : 0ULL;
}

uint64_t
mano_resource_store_available_bytes(const mano_resource_store_t *store) {
    return store != NULL ? store->available_bytes : 0ULL;
}

uint64_t
mano_resource_store_received_bytes(const mano_resource_store_t *store) {
    return store != NULL ? store->received_bytes : 0ULL;
}
