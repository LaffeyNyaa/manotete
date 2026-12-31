#include "manotete/game/net/session_net.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/net/session_private.h"

bool mano_session_request_role(mano_session_t *session,
                               const mano_playable_role_t *role) {
    if (session == NULL || role == NULL || role->id == NULL ||
        role->id[0] == '\0') {
        return false;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->claim_requested) {
        return false;
    }

    if (ctx->claim_sent) {
        ctx->character_offered = false;
        ctx->manifest_started = false;
        ctx->manifest_sent = false;
        ctx->offers_sent = 0U;
    }

    mano_playable_role_t copy;
    memset(&copy, 0, sizeof(copy));
    copy.id = mano_net_str_dup(role->id, strlen(role->id));

    copy.name = mano_net_str_dup(role->name != NULL ? role->name : "",
                                 role->name != NULL ? strlen(role->name) : 0U);

    copy.preview =
        mano_net_str_dup(role->preview != NULL ? role->preview : "",
                         role->preview != NULL ? strlen(role->preview) : 0U);

    if (copy.id == NULL || copy.name == NULL ||
        (role->preview != NULL && copy.preview == NULL)) {
        mano_playable_role_destroy(&copy);
        return false;
    }

    memcpy(copy.color, role->color, sizeof(copy.color));
    memcpy(copy.preview_hash, role->preview_hash, sizeof(copy.preview_hash));
    copy.local_index = role->local_index;
    copy.resource_owner = role->resource_owner;
    copy.has_local = role->has_local;
    copy.has_preview_hash = role->has_preview_hash;
    copy.unique = role->unique;
    copy.taken = role->taken;

    mano_playable_role_destroy(&ctx->claim);
    ctx->claim = copy;
    ctx->claim_requested = true;
    ctx->observer_requested = false;
    mano_session_net_try_claim(session);
    return true;
}

bool mano_session_request_observer(mano_session_t *session) {
    if (session == NULL) {
        return false;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->claim_requested || ctx->observer_requested ||
        ctx->claim_sent || ctx->room == NULL) {
        return false;
    }

    ctx->observer_requested = true;
    ctx->room->observer = true;
    mano_session_net_try_claim(session);
    return true;
}

void mano_session_net_try_claim(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->claim_sent || ctx->room == NULL ||
        ctx->room->self_id == 0U) {
        return;
    }

    if (!ctx->claim_requested && !ctx->observer_requested) {
        return;
    }

    if (!ctx->welcome_received) {
        return;
    }

    ctx->claim_sent = true;
    mano_session_private_set_stage(session, MANO_SESSION_STAGE_LOADING);
    ctx->loading_step = (uint8_t)MANO_SESSION_LOADING_SYNC;

    mano_message_claim_t claim;
    memset(&claim, 0, sizeof(claim));

    if (!ctx->observer_requested) {
        const size_t id_size =
            ctx->claim.id != NULL
                ? mano_text_length(ctx->claim.id, MANO_NET_ID_CAPACITY - 1U)
                : 0U;

        const size_t name_size =
            ctx->claim.name != NULL
                ? mano_text_length(ctx->claim.name, MANO_NET_NAME_CAPACITY - 1U)
                : 0U;

        memcpy(claim.character_id, ctx->claim.id, id_size);
        memcpy(claim.character_name, ctx->claim.name, name_size);
        memcpy(claim.color, ctx->claim.color, sizeof(claim.color));
    }

    (void)mano_session_client_send(session, MANO_MSG_ENTER, &claim,
                                   sizeof(claim));
}

bool mano_session_net_connected(const mano_session_t *session) {
    if (session == NULL) {
        return false;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    return ctx != NULL && ctx->client_connected;
}

uint64_t mano_session_net_last_receive(const mano_session_t *session) {
    if (session == NULL) {
        return 0ULL;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    return ctx != NULL ? ctx->speed_ticks : 0ULL;
}

void mano_session_net_account_bytes(mano_session_t *session, uint64_t received,
                                    uint64_t sent) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->speed_received_bytes += received;
    ctx->speed_sent_bytes += sent;
}
