#include "manotete/game/net/session_room.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load_owned.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"

#define MANO_CATALOG_MIRROR_INTERVAL_MS 100ULL

void mano_session_room_mirror_catalog(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->server == NULL || ctx->resources == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();
    mano_server_state_t *server = (mano_server_state_t *)ctx->server;
    mano_server_data_t *data = mano_server_state_data(server);

    if (data == NULL) {
        return;
    }

    const size_t catalog_count = data->catalog.count;

    if (catalog_count == ctx->mirror_entries &&
        now - ctx->mirror_ticks < MANO_CATALOG_MIRROR_INTERVAL_MS) {
        return;
    }

    if (catalog_count < ctx->mirror_entries) {
        ctx->resolved_entries = 0U;
    }

    ctx->mirror_entries = catalog_count;
    ctx->mirror_ticks = now;

    mano_resource_store_t *store = (mano_resource_store_t *)ctx->resources;

    for (size_t index = 0U; index < catalog_count; ++index) {
        const mano_server_catalog_entry_t *entry = &data->catalog.items[index];

        int local = mano_resource_store_find(
            store, entry->owner, entry->rel,
            mano_text_length(entry->rel, sizeof(entry->rel)));

        if (local < 0) {
            local = mano_resource_store_add(
                store, entry->hash, entry->size, entry->kind, entry->owner,
                entry->rel, mano_text_length(entry->rel, sizeof(entry->rel)));
        }

        if (local >= 0) {
            const mano_server_resource_t *resource =
                mano_server_resource_by_hash(data, entry->hash);

            if (resource != NULL && resource->available &&
                resource->path[0] != '\0') {
                mano_resource_store_set_path(
                    store, local, resource->path,
                    mano_text_length(resource->path, sizeof(resource->path)));
            }
        }
    }
}

void mano_session_room_set_error(mano_session_t *session, const char *key,
                                 size_t key_size) {
    if (session == NULL || key == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx != NULL) {
        mano_session_private_fail(session, key, key_size);
    }
}

void mano_session_room_apply_state(mano_session_t *session,
                                   const mano_message_room_state_t *state) {
    if (session == NULL || state == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->last_room_state = *state;
    ctx->room_state_seen = true;

    mano_play_player_list_t removed;
    memset(&removed, 0, sizeof(removed));

    (void)mano_play_room_apply_room_state(
        ctx->room, state, ctx->stage == (uint8_t)MANO_SESSION_STAGE_PLAYING,
        &removed);

    mano_play_player_list_destroy(&removed);

    mano_session_room_apply_music(session, state->global_music_index);
}

void mano_session_room_apply_music(mano_session_t *session, uint32_t index) {
    if (session == NULL) {
        return;
    }

    mano_play_room_t *room = mano_session_room(session);

    if (room != NULL) {
        room->global_music_index = index;
    }
}

void mano_session_room_serve(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->server == NULL) {
        return;
    }

    mano_server_state_t *server = (mano_server_state_t *)ctx->server;

    // The room opens only once the host has arrived on character selection
    // (or immediately for a headless room); until then remote peers are
    // refused with `netHostPreparing`.
    if (ctx->stage == (uint8_t)MANO_SESSION_STAGE_PREVIEW ||
        ctx->stage == (uint8_t)MANO_SESSION_STAGE_SERVING) {
        mano_server_state_open_room(server);
    }

    mano_server_data_t *data = mano_server_state_data(server);

    if (data != NULL) {
        mano_message_room_state_t snapshot;
        memset(&snapshot, 0, sizeof(snapshot));
        mano_server_build_room_state(data, &snapshot);
        mano_session_room_apply_state(session, &snapshot);
    }

    mano_session_room_mirror_catalog(session);
}

void mano_session_room_restore_history(mano_session_t *session,
                                       const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_history_t *header = (const mano_message_history_t *)data;
    const uint8_t *body = (const uint8_t *)data + sizeof(*header);
    const size_t count = header->count;

    if (count == 0U || size < sizeof(*header) ||
        size < sizeof(*header) + count * sizeof(mano_message_history_line_t)) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    (void)mano_play_room_restore_history(
        ctx->room, (const mano_message_history_line_t *)body, count);
}

mano_status_t mano_session_room_repair_text(mano_session_t *session,
                                            uint32_t speaker, char *text,
                                            size_t capacity) {
    if (text == NULL || capacity == 0U || text[0] == '\0') {
        return MANO_ERR_INVALID;
    }

    const size_t size = mano_text_length(text, capacity - 1U);
    const mano_text_result_t clean = mano_play_sanitize_room_text(text, size);

    if (clean.status != MANO_OK || clean.text == NULL) {
        return MANO_ERR_INVALID;
    }

    const bool changed =
        !mano_net_text_equal(text, size, clean.text, strlen(clean.text));

    if (changed) {
        mano_net_field_copy(text, capacity, clean.text, strlen(clean.text));
    }

    free(clean.text);

    (void)session;
    (void)speaker;
    if (changed) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

void mano_session_room_chat_rejected(mano_session_t *session, uint32_t reason) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->chat_pending = false;

    (void)mano_net_str_set(&ctx->room->moderation_notice,
                           "playModerationRejected",
                           sizeof("playModerationRejected") - 1U);

    ctx->room->moderation_notice_ticks = mano_net_ticks();
    (void)reason;
}
