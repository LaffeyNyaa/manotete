#include "manotete/game/net/session_resources.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_manifest.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load_owned.h"
#include "manotete/game/net/session_messages.h"

#define MANO_SESSION_OFFERS_PER_FRAME 4U

mano_status_t mano_session_resources_enqueue_offer(
    mano_session_t *session, const char *rel, size_t rel_size, const char *path,
    size_t path_size, uint8_t kind, uint32_t owner,
    const uint8_t hash[MANO_HASH_SIZE], uint32_t size) {
    if (session == NULL || rel == NULL || rel_size == 0U || path == NULL ||
        path_size == 0U || hash == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return MANO_ERR_INVALID;
    }

    for (size_t index = 0U; index < ctx->offer_done.count; ++index) {
        const mano_offer_job_t *job = &ctx->offer_done.items[index];

        if (job->rel != NULL &&
            mano_net_text_equal(job->rel, strlen(job->rel), rel, rel_size)) {
            return MANO_OK;
        }
    }

    mano_offer_job_t job;
    memset(&job, 0, sizeof(job));
    job.rel = mano_net_str_dup(rel, rel_size);
    job.path = mano_net_str_dup(path, path_size);
    job.kind = kind;
    job.owner = owner;
    job.size = size;
    memcpy(job.hash, hash, MANO_HASH_SIZE);

    if (job.rel == NULL || job.path == NULL) {
        free(job.rel);
        free(job.path);
        return MANO_ERR_INVALID;
    }

    MANO_NET_LIST_PUSH(&ctx->offer_done, job);
    return MANO_OK;
}

static mano_status_t mano_session_resources_offer_file(mano_session_t *session,
                                                       uint32_t owner,
                                                       const char *rel,
                                                       size_t rel_size,
                                                       uint8_t kind) {
    if (rel == NULL || rel_size == 0U) {
        return MANO_ERR_INVALID;
    }

    const int index = mano_session_owned_find_rel(session, rel, rel_size);

    if (index < 0) {
        return MANO_ERR_INVALID;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    const mano_owned_resource_t *row = &ctx->owned.items[(size_t)index];

    return mano_session_resources_enqueue_offer(
        session, rel, rel_size, row->path,
        row->path != NULL ? strlen(row->path) : 0U, kind, owner, row->hash,
        row->size);
}

void mano_session_resources_offer_character(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->character_offered) {
        return;
    }

    if (ctx->claim.id == NULL || ctx->claim.id[0] == '\0') {
        return;
    }

    const size_t id_size = strlen(ctx->claim.id);
    char *rel = mano_character_json_rel(ctx->claim.id, id_size);

    if (rel == NULL) {
        return;
    }

    ctx->character_offered = true;
    const uint32_t owner = ctx->claim.resource_owner;

    const int store_index =
        ctx->resources != NULL
            ? mano_resource_store_find(
                  (const mano_resource_store_t *)ctx->resources, owner, rel,
                  strlen(rel))
            : -1;

    if (store_index >= 0) {
        const mano_resource_entry_t *entry = mano_resource_store_at(
            (const mano_resource_store_t *)ctx->resources, (size_t)store_index);

        if (entry != NULL && entry->available) {
            (void)mano_session_owned_add(
                session, entry->hash, entry->size,
                (uint8_t)MANO_RESOURCE_CHARACTER_JSON, owner, rel, strlen(rel),
                entry->path,
                mano_text_length(entry->path, sizeof(entry->path)));

            (void)mano_session_resources_offer_file(
                session, owner, rel, strlen(rel),
                (uint8_t)MANO_RESOURCE_CHARACTER_JSON);
        }
    }

    const mano_character_t *character = NULL;

    if (mano_library_character(ctx->game, ctx->claim.id, id_size, &character) ==
            MANO_OK &&
        character != NULL) {
        for (size_t index = 0U; index < character->expressions.count; ++index) {
            const mano_expression_t *expr =
                &character->expressions.items[index];

            if (expr->sprite != NULL) {
                (void)mano_session_resources_offer_file(
                    session, owner, expr->sprite, strlen(expr->sprite),
                    (uint8_t)MANO_RESOURCE_CHARACTER_SPRITE);
            }
        }
    }

    free(rel);
}

void mano_session_resources_offer_map(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->map_offered || !ctx->host) {
        return;
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room == NULL || room->map_id == NULL || room->map_id[0] == '\0') {
        return;
    }

    ctx->map_offered = true;
    char *rel = mano_map_json_rel(room->map_id, strlen(room->map_id));

    if (rel == NULL) {
        return;
    }

    (void)mano_session_resources_offer_file(session, 0U, rel, strlen(rel),
                                            (uint8_t)MANO_RESOURCE_MAP_JSON);

    free(rel);
}

void mano_session_resources_offer_prepared(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->prepared_offered || ctx->resources == NULL) {
        return;
    }

    ctx->prepared_offered = true;

    const mano_resource_store_t *store =
        (const mano_resource_store_t *)ctx->resources;

    const mano_resource_entry_list_t *entries =
        mano_resource_store_entries(store);

    if (entries == NULL) {
        return;
    }

    for (size_t index = 0U; index < entries->count; ++index) {
        const mano_resource_entry_t *entry = &entries->items[index];

        if (!entry->available || entry->owner != 0U) {
            continue;
        }

        (void)mano_session_owned_add(
            session, entry->hash, entry->size, entry->kind, entry->owner,
            entry->rel, mano_text_length(entry->rel, sizeof(entry->rel)),
            entry->path, mano_text_length(entry->path, sizeof(entry->path)));

        (void)mano_session_resources_enqueue_offer(
            session, entry->rel,
            mano_text_length(entry->rel, sizeof(entry->rel)), entry->path,
            mano_text_length(entry->path, sizeof(entry->path)), entry->kind,
            entry->owner, entry->hash, entry->size);
    }
}

void mano_session_resources_update(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    size_t sent = 0U;

    for (size_t index = 0U;
         index < ctx->offer_done.count && sent < MANO_SESSION_OFFERS_PER_FRAME;
         ++index) {
        mano_offer_job_t *job = &ctx->offer_done.items[index];

        if (job->ok) {
            continue;
        }

        mano_message_upload_offer_t offer;
        memset(&offer, 0, sizeof(offer));
        memcpy(offer.hash, job->hash, MANO_HASH_SIZE);
        offer.size = job->size;
        offer.owner = job->owner;
        offer.kind = job->kind;

        if (job->rel != NULL) {
            mano_net_field_copy(offer.rel, sizeof(offer.rel), job->rel,
                                strlen(job->rel));
        }

        if (mano_session_client_send(session, MANO_MSG_UPLOAD_OFFER, &offer,
                                     sizeof(offer)) == MANO_OK) {
            job->ok = true;
            ++ctx->offers_sent;
            ++sent;
        }
    }

    if (sent == MANO_SESSION_OFFERS_PER_FRAME) {
        return;
    }

    mano_session_pump_upload_request(session);
}
