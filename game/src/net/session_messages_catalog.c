#include "manotete/game/net/session_messages_catalog.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_downloads.h"
#include "manotete/game/net/session_load_owned.h"

static int
mano_session_messages_chunk_target(const mano_session_context_t *ctx,
                                   const uint8_t hash[MANO_HASH_SIZE]) {
    if (ctx == NULL || ctx->resources == NULL || hash == NULL) {
        return -1;
    }

    const mano_resource_store_t *store =
        (const mano_resource_store_t *)ctx->resources;

    const mano_resource_entry_list_t *entries =
        mano_resource_store_entries(store);

    if (entries == NULL) {
        return -1;
    }

    int missing = -1;

    for (size_t index = 0U; index < entries->count; ++index) {
        if (mano_net_hash_equal(entries->items[index].hash, hash) != MANO_OK) {
            continue;
        }

        if (mano_resource_store_downloading(store, (int)index)) {
            return (int)index;
        }

        if (!entries->items[index].available && missing < 0) {
            missing = (int)index;
        }
    }

    return missing;
}

static void
mano_session_messages_resolve_entry(mano_session_t *session,
                                    const mano_message_catalog_entry_t *entry) {
    if (session == NULL || entry == NULL) {
        return;
    }

    if (entry->kind > (uint8_t)MANO_RESOURCE_ITEM_IMAGE) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->resources == NULL) {
        return;
    }

    mano_resource_store_t *store = (mano_resource_store_t *)ctx->resources;
    const size_t rel_size = mano_text_length(entry->rel, sizeof(entry->rel));

    int index =
        mano_resource_store_find(store, entry->owner, entry->rel, rel_size);

    if (index < 0) {
        index = mano_resource_store_add(store, entry->hash, entry->size,
                                        entry->kind, entry->owner, entry->rel,
                                        rel_size);
    }

    if (index < 0) {
        return;
    }

    mano_resource_entry_t *row =
        mano_resource_store_at_mut(store, (size_t)index);

    if (row == NULL) {
        return;
    }

    row->fetchable = entry->available != 0U;

    const bool item_image = entry->kind == (uint8_t)MANO_RESOURCE_ITEM_IMAGE;

    const bool provided_here =
        item_image ||
        entry->owner ==
            (uint32_t)((mano_session_context_t *)mano_session_context(session))
                ->claim.resource_owner ||
        (ctx->host && entry->owner == 0U);

    if (provided_here) {
        const int owned_index =
            mano_session_owned_find_hash(session, entry->hash);

        if (owned_index >= 0) {
            const char *path = ctx->owned.items[(size_t)owned_index].path;

            if (path != NULL && path[0] != '\0') {
                mano_resource_store_set_path(store, index, path, strlen(path));
            }
        }
    }

    if (!row->available && ctx->has_thumbnail_hash &&
        ctx->thumbnail_path == NULL &&
        mano_net_hash_equal(entry->hash, ctx->thumbnail_hash) == MANO_OK) {
        char *path = mano_resource_store_cache_file(store, entry->hash,
                                                    entry->rel, rel_size);

        if (path != NULL) {
            (void)mano_net_str_set(&ctx->thumbnail_path, path, strlen(path));
            free(path);
        }
    }
}

void mano_session_apply_catalog_batch(mano_session_t *session, const void *data,
                                      size_t size) {
    if (session == NULL || data == NULL) {
        return;
    }

    mano_catalog_entry_list_t batch;
    memset(&batch, 0, sizeof(batch));

    if (mano_protocol_wire_decode_catalog_batch((const uint8_t *)data, size,
                                                &batch) != MANO_OK) {
        return;
    }

    for (size_t index = 0U; index < batch.count; ++index) {
        mano_session_messages_resolve_entry(session, &batch.items[index]);
    }

    if (batch.count > 0U) {
        mano_session_context_t *ctx = mano_session_context(session);

        if (ctx != NULL) {
            ctx->catalog_state_dirty = true;
        }
    }

    MANO_NET_LIST_DESTROY(&batch);
}

void mano_session_apply_catalog_end(mano_session_t *session) {
    if (session != NULL) {
        mano_session_context_t *ctx = mano_session_context(session);

        if (ctx != NULL) {
            ctx->catalog_complete = true;
        }
    }
}

void mano_session_apply_catalog_remove(mano_session_t *session,
                                       const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_catalog_remove_t *remove =
        (const mano_message_catalog_remove_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx != NULL && ctx->resources != NULL) {
        mano_resource_store_remove_owner(
            (mano_resource_store_t *)ctx->resources, remove->owner);

        ctx->catalog_state_dirty = true;
    }
}

void mano_session_apply_upload_request(mano_session_t *session,
                                       const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_upload_request_t *request =
        (const mano_message_upload_request_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->upload_loading || ctx->upload_done.count > 0U) {
        return;
    }

    const int owned_index =
        mano_session_owned_find_hash(session, request->hash);

    if (owned_index < 0) {
        return;
    }

    const mano_owned_resource_t *owned = &ctx->owned.items[(size_t)owned_index];

    if (owned->path == NULL || owned->path[0] == '\0') {
        return;
    }

    const mano_bytes_result_t bytes =
        mano_file_io_read(owned->path, strlen(owned->path));

    if (bytes.status != MANO_OK || bytes.data == NULL) {
        return;
    }

    const mano_sha256_digest_t digest =
        mano_sha256_hash(bytes.data, bytes.size);

    mano_upload_job_t job;
    memset(&job, 0, sizeof(job));

    job.rel = owned->rel != NULL
                  ? mano_net_str_dup(owned->rel, strlen(owned->rel))
                  : NULL;

    job.path = mano_net_str_dup(owned->path, strlen(owned->path));
    job.kind = owned->kind;
    job.owner = owned->owner;
    memcpy(job.requested, request->hash, MANO_HASH_SIZE);
    memcpy(job.digest, digest.bytes, sizeof(job.digest));
    job.data = bytes.data;
    job.size = bytes.size;
    job.read = true;

    if (job.rel == NULL || job.path == NULL) {
        free(job.rel);
        free(job.path);
        free(job.data);
        return;
    }

    MANO_NET_LIST_PUSH(&ctx->upload_done, job);
    ctx->upload_loading = true;
}

void mano_session_apply_upload_done(mano_session_t *session, const void *data,
                                    size_t size) {
    (void)data;
    (void)size;

    if (session != NULL) {
        mano_session_context_t *ctx = mano_session_context(session);

        if (ctx != NULL) {
            ctx->uploads_done = true;
        }
    }
}

void mano_session_apply_resource_ready(mano_session_t *session,
                                       const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_resource_ready_t *ready =
        (const mano_message_resource_ready_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->resources == NULL) {
        return;
    }

    const int index = mano_resource_store_find_hash(
        (const mano_resource_store_t *)ctx->resources, ready->hash);

    if (index >= 0) {
        mano_resource_entry_t *row = mano_resource_store_at_mut(
            (mano_resource_store_t *)ctx->resources, (size_t)index);

        if (row != NULL) {
            row->fetchable = true;
        }
    }
}

void mano_session_apply_resource_part(mano_session_t *session, const void *data,
                                      size_t size) {
    if (session == NULL || data == NULL ||
        size < sizeof(mano_message_resource_part_t)) {
        return;
    }

    const mano_message_resource_part_t *part =
        (const mano_message_resource_part_t *)data;

    const uint8_t *body = (const uint8_t *)data + sizeof(*part);

    if (size - sizeof(*part) != part->bytes) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->resources == NULL) {
        return;
    }

    const int index = mano_session_messages_chunk_target(ctx, part->hash);

    if (index < 0) {
        return;
    }

    mano_resource_store_t *store = (mano_resource_store_t *)ctx->resources;

    const mano_resource_chunk_header_t header = {
        .chunk_index = part->chunk_index,
        .chunk_count = part->chunk_count,
        .total_size = part->total_size,
    };

    if (mano_resource_store_begin_download(store, index, part->chunk_count,
                                           part->total_size) != MANO_OK) {
        (void)mano_resource_store_reset_download(store, index);

        (void)mano_resource_store_begin_download(
            store, index, part->chunk_count, part->total_size);
    }

    bool completed = false;

    (void)mano_resource_store_receive_chunk(store, index, &header,
                                            part->chunk_index, body,
                                            part->bytes, &completed);

    mano_session_downloads_report_state(session);
}
