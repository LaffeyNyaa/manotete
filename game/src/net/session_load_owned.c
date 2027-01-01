#include "manotete/game/net/session_load_owned.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"

mano_status_t mano_session_owned_add(mano_session_t *session,
                                     const uint8_t hash[MANO_HASH_SIZE],
                                     uint32_t size, uint8_t kind,
                                     uint32_t owner, const char *rel,
                                     size_t rel_size, const char *path,
                                     size_t path_size) {
    if (session == NULL || hash == NULL || rel == NULL || rel_size == 0U ||
        path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return MANO_ERR_STATE;
    }

    char *rel_copy = mano_net_str_dup(rel, rel_size);
    char *path_copy = mano_net_str_dup(path, path_size);

    if (rel_copy == NULL || path_copy == NULL) {
        free(rel_copy);
        free(path_copy);
        return MANO_ERR_ALLOC;
    }

    const int index = mano_session_owned_find_rel(session, rel, rel_size);

    if (index >= 0) {
        mano_owned_resource_t *row = &ctx->owned.items[(size_t)index];
        memcpy(row->hash, hash, MANO_HASH_SIZE);
        row->size = size;
        row->kind = kind;
        row->owner = owner;
        free(row->rel);
        free(row->path);
        row->rel = rel_copy;
        row->path = path_copy;
        return MANO_OK;
    }

    const size_t next_index = ctx->owned.count;
    MANO_NET_LIST_PUSH(&ctx->owned, (mano_owned_resource_t){0});

    if (next_index >= ctx->owned.count) {
        free(rel_copy);
        free(path_copy);
        return MANO_ERR_ALLOC;
    }

    mano_owned_resource_t *row = &ctx->owned.items[next_index];
    memset(row, 0, sizeof(*row));
    memcpy(row->hash, hash, MANO_HASH_SIZE);
    row->rel = rel_copy;
    row->path = path_copy;
    row->kind = kind;
    row->owner = owner;
    row->size = size;
    return MANO_OK;
}

int mano_session_owned_find_hash(const mano_session_t *session,
                                 const uint8_t hash[MANO_HASH_SIZE]) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || hash == NULL) {
        return -1;
    }

    for (size_t index = 0U; index < ctx->owned.count; ++index) {
        if (mano_net_hash_equal(ctx->owned.items[index].hash, hash) ==
            MANO_OK) {
            return (int)index;
        }
    }

    return -1;
}

int mano_session_owned_find_rel(const mano_session_t *session, const char *rel,
                                size_t rel_size) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || rel == NULL) {
        return -1;
    }

    for (size_t index = 0U; index < ctx->owned.count; ++index) {
        const char *stored = ctx->owned.items[index].rel;

        if (stored != NULL &&
            mano_net_text_equal(stored, strlen(stored), rel, rel_size)) {
            return (int)index;
        }
    }

    return -1;
}

void mano_session_owned_release(mano_session_t *session, uint32_t player_id) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    for (size_t index = ctx->owned.count; index > 0U; --index) {
        mano_owned_resource_t *row = &ctx->owned.items[index - 1U];

        if (row->owner == player_id) {
            free(row->rel);
            free(row->path);
            MANO_NET_LIST_REMOVE_AT(&ctx->owned, index - 1U);
        }
    }
}
