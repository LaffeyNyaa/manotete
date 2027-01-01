#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/resource_store.h"

bool mano_resource_store_downloading(const mano_resource_store_t *store,
                                     int index) {
    if (store == NULL || index < 0) {
        return false;
    }

    const mano_resource_entry_t *entry =
        mano_resource_store_at(store, (size_t)index);

    return entry != NULL && !entry->available &&
           entry->incoming_chunk_count > 0U;
}

int mano_resource_store_first_downloading(const mano_resource_store_t *store) {
    if (store == NULL) {
        return -1;
    }

    const mano_resource_entry_list_t *entries =
        mano_resource_store_entries(store);

    for (size_t index = 0U; index < entries->count; ++index) {
        if (mano_resource_store_downloading(store, (int)index)) {
            return (int)index;
        }
    }

    return -1;
}

void mano_resource_store_reset_download(mano_resource_store_t *store,
                                        int index) {
    mano_resource_entry_t *entry =
        store != NULL && index >= 0
            ? mano_resource_store_at_mut(store, (size_t)index)
            : NULL;

    if (entry == NULL) {
        return;
    }

    entry->incoming_chunks = 0U;
    entry->incoming_chunk_count = 0U;
    entry->incoming_bytes = 0U;
    entry->path[0] = '\0';
}

mano_status_t mano_resource_store_begin_download(mano_resource_store_t *store,
                                                 int index,
                                                 uint32_t chunk_count,
                                                 uint32_t total_size) {
    if (store == NULL || index < 0 || chunk_count == 0U) {
        return MANO_ERR_IO;
    }

    mano_resource_entry_t *entry =
        mano_resource_store_at_mut(store, (size_t)index);

    if (entry == NULL || entry->available || entry->size != total_size) {
        return MANO_ERR_IO;
    }

    char *path = mano_resource_store_cache_file(store, entry->hash, entry->rel,
                                                strlen(entry->rel));

    if (path == NULL) {
        return MANO_ERR_IO;
    }

    const char *slash = strrchr(path, '/');

    if (slash != NULL) {
        char *dir = mano_net_str_dup(path, (size_t)(slash - path));
        (void)mano_file_io_make_dir(dir, strlen(dir));
        free(dir);
    }

    const size_t path_size = strlen(path);

    const bool started =
        mano_file_io_write(path, path_size, NULL, 0U) == MANO_OK;

    if (started) {
        entry->incoming_chunks = 0U;
        entry->incoming_chunk_count = chunk_count;
        entry->incoming_bytes = 0U;

        memcpy(entry->path, path,
               path_size < sizeof(entry->path) - 1U ? path_size
                                                    : sizeof(entry->path) - 1U);
    }

    free(path);
    if (started) {
        return MANO_OK;
    }

    return MANO_ERR_IO;
}

mano_status_t
mano_resource_store_receive_chunk(mano_resource_store_t *store, int index,
                                  const mano_resource_chunk_header_t *chunk,
                                  uint32_t offset, const uint8_t *data,
                                  size_t size, bool *out_completed) {
    if (out_completed != NULL) {
        *out_completed = false;
    }

    if (store == NULL || index < 0 || chunk == NULL || data == NULL ||
        offset > (uint32_t)UINT32_MAX - (uint32_t)size) {
        return MANO_ERR_INVALID;
    }

    mano_resource_entry_t *entry =
        mano_resource_store_at_mut(store, (size_t)index);

    if (entry == NULL || entry->available ||
        entry->incoming_chunk_count == 0U ||
        chunk->chunk_index != entry->incoming_chunks ||
        chunk->chunk_index >= entry->incoming_chunk_count ||
        offset != entry->incoming_bytes ||
        (uint64_t)offset + (uint64_t)size > (uint64_t)entry->size) {
        return MANO_ERR_INVALID;
    }

    /* Re-read the accumulated prefix and append the verified chunk; the file
       stays a `.part` sibling until its last chunk matches the announced hash.
     */
    mano_bytes_result_t prefix =
        entry->path[0] != '\0'
            ? mano_file_io_read(entry->path, strlen(entry->path))
            : (mano_bytes_result_t){MANO_OK, malloc(1U), 0U};

    if (prefix.status != MANO_OK || prefix.data == NULL) {
        free(prefix.data);
        return MANO_ERR_INVALID;
    }

    uint8_t *joined = malloc(prefix.size + size);

    if (joined == NULL) {
        free(prefix.data);
        return MANO_ERR_INVALID;
    }

    if (prefix.size > 0U) {
        memcpy(joined, prefix.data, prefix.size);
    }

    memcpy(joined + prefix.size, data, size);
    free(prefix.data);

    const bool last = chunk->chunk_index + 1U == entry->incoming_chunk_count;
    bool ok = false;

    if (last) {
        const mano_sha256_digest_t digest =
            mano_sha256_hash(joined, prefix.size + size);

        if (memcmp(digest.bytes, entry->hash, MANO_HASH_SIZE) == 0) {
            char *final_path = mano_resource_store_store_verified(
                store, entry->hash, entry->rel, strlen(entry->rel), joined,
                prefix.size + size);

            ok = final_path != NULL;
            free(final_path);

            if (ok && out_completed != NULL) {
                *out_completed = true;
            }
        }
    } else {
        ok = mano_file_io_write(entry->path, strlen(entry->path), joined,
                                prefix.size + size) == MANO_OK;
    }

    if (ok) {
        entry->incoming_chunks = chunk->chunk_index + 1U;
        entry->incoming_bytes += (uint32_t)size;

        if (last) {
            entry->incoming_chunk_count = 0U;
        }
    }

    free(joined);
    if (ok) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}
