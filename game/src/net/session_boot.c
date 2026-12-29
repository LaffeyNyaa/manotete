#include "manotete/game/net/session_boot.h"

#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_resources.h"

void mano_session_boot_advance(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->boot == MANO_SESSION_BOOT_DONE) {
        return;
    }

    if (!ctx->server_started && ctx->boot == MANO_SESSION_BOOT_BIND_SERVER) {
        ctx->server_started = true;
        ctx->boot = MANO_SESSION_BOOT_PREPARE_ROLES;
        mano_session_boot_publish_local(session);
    }

    if (ctx->boot == MANO_SESSION_BOOT_PREPARE_ROLES) {
        ctx->boot = MANO_SESSION_BOOT_CONNECT;
    }

    if (ctx->boot == MANO_SESSION_BOOT_CONNECT) {
        ctx->boot = MANO_SESSION_BOOT_WAIT_READY;
        mano_session_private_set_stage(session, MANO_SESSION_STAGE_SERVING);
    }

    if (ctx->boot == MANO_SESSION_BOOT_WAIT_READY) {
        ctx->boot = MANO_SESSION_BOOT_VOICE_CLONE;
        mano_session_boot_start_voice(session);
    }

    if (ctx->boot == MANO_SESSION_BOOT_VOICE_CLONE) {
        ctx->boot = MANO_SESSION_BOOT_DONE;
    }
}

bool mano_session_boot_hash_next(mano_session_t *session) {
    if (session == NULL) {
        return false;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->boot_hash_count == 0U) {
        return false;
    }

    const size_t index = ctx->boot_hash_done;

    if (index >= ctx->boot_hash_count) {
        return false;
    }

    const char *path = ctx->boot_hash_paths[index];
    mano_sha256_digest_t digest;

    if (path != NULL && mano_sha256_hash_file(path, &digest) == MANO_OK) {
        ++ctx->boot_hash_done;
        return true;
    }

    ++ctx->boot_hash_done;
    return false;
}

void mano_session_boot_collect(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->boot_hash_done >= ctx->boot_hash_total &&
        ctx->boot_hash_total != 0U) {
        ctx->boot_hash_total = ctx->boot_hash_done;
    }
}

char **mano_session_boot_paths(const mano_session_t *session,
                               size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (session == NULL || out_count == NULL) {
        return NULL;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    *out_count = ctx->boot_hash_count;
    return ctx->boot_hash_paths;
}

void mano_session_boot_publish_local(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_resources_offer_character(session);
    mano_session_resources_offer_map(session);
    mano_session_resources_offer_prepared(session);
    mano_session_resources_update(session);
}

void mano_session_boot_start_voice(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    ctx->voice_started = mano_net_ticks();
}
