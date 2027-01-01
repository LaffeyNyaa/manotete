#include "manotete/game/net/session_downloads.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session_private.h"

#define MANO_SESSION_NEED_RETRY_MS 1500ULL
#define MANO_SESSION_NEED_LIMIT 64U

bool mano_session_downloads_is_preview(const mano_session_t *session,
                                       size_t index) {
    if (session == NULL) {
        return false;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    return index < ctx->boot_hash_count;
}

int mano_session_downloads_active(const mano_session_t *session) {
    if (session == NULL) {
        return -1;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx->upload_done.count > 0U) {
        return 0;
    }

    return ctx->pending_downloads.count > 0U ? 1 : -1;
}

bool mano_session_downloads_need_pending(const mano_session_t *session,
                                         const uint8_t hash[MANO_HASH_SIZE]) {
    if (session == NULL || hash == NULL) {
        return false;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    for (size_t index = 0U; index < ctx->pending_downloads.count; ++index) {
        if (mano_net_hash_equal(ctx->pending_downloads.items[index].hash,
                                hash) == MANO_OK) {
            return true;
        }
    }

    return false;
}

void mano_session_downloads_prune(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < ctx->pending_downloads.count;) {
        const mano_pending_download_t *need =
            &ctx->pending_downloads.items[index];

        if (now - need->requested_ticks > 60000ULL) {
            MANO_NET_LIST_REMOVE_AT(&ctx->pending_downloads, index);
        } else {
            ++index;
        }
    }
}

void mano_session_downloads_retry(mano_session_t *session, uint64_t now) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    bool sent = false;

    for (size_t index = 0U; index < ctx->pending_downloads.count; ++index) {
        mano_pending_download_t *need = &ctx->pending_downloads.items[index];

        if (now - need->requested_ticks < MANO_SESSION_NEED_RETRY_MS) {
            continue;
        }

        need->requested_ticks = now;

        (void)mano_session_client_send(session, MANO_MSG_RESOURCE_NEED,
                                       need->hash, MANO_HASH_SIZE);

        sent = true;
    }

    if (sent) {
        ctx->last_reported_missing = (uint32_t)ctx->pending_downloads.count;
    }
}

void mano_session_downloads_resolve_library(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    ctx->library_resolved = true;
}

void mano_session_downloads_request(mano_session_t *session,
                                    bool preview_only) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint64_t now = mano_net_ticks();

    if (ctx->pending_downloads.count >= MANO_SESSION_NEED_LIMIT) {
        return;
    }

    for (size_t index = 0U; index < ctx->room_scripts_count; ++index) {
        (void)ctx->room_scripts[index];
    }

    for (size_t index = 0U; index < ctx->boot_hash_count; ++index) {
        (void)preview_only;
        (void)ctx->boot_hash_paths[index];
    }

    for (size_t index = 0U; index < ctx->pending_downloads.count; ++index) {
        ctx->pending_downloads.items[index].requested_ticks = now;
    }
}

void mano_session_downloads_report_state(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint32_t missing = (uint32_t)ctx->pending_downloads.count;

    if (missing == ctx->last_reported_missing) {
        return;
    }

    ctx->last_reported_missing = missing;
    mano_message_catalog_state_t message;
    message.missing = missing;

    (void)mano_session_client_send(session, MANO_MSG_CATALOG_STATE, &message,
                                   sizeof(message));
}
