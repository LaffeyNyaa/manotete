#include "manotete/game/net/session_loading.h"

#include <stdio.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/session_private.h"

const char *mano_session_wait_title(mano_accept_wait_t reason) {
    switch (reason) {
    case MANO_ACCEPT_WAIT_READY:
        return "waitReady";
    case MANO_ACCEPT_WAIT_RESOURCES:
        return "waitResources";
    case MANO_ACCEPT_WAIT_UPLOADS:
        return "waitUploads";
    case MANO_ACCEPT_WAIT_VOICE_ROLE:
        return "waitVoiceRole";
    case MANO_ACCEPT_WAIT_VOICE_PRINT:
        return "waitVoicePrint";
    case MANO_ACCEPT_WAIT_NONE:
    default:
        return "waitNone";
    }
}

void mano_session_wait_detail(const mano_session_t *session, char *out,
                              size_t capacity) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    out[0] = '\0';

    if (session == NULL) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    snprintf(out, capacity, "%u", (unsigned)ctx->wait_missing);
}

void mano_session_format_sync_stats(const mano_session_t *session, char *out,
                                    size_t capacity) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    out[0] = '\0';

    if (session == NULL) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    snprintf(out, capacity, "%.1f KB/s  %u", (double)ctx->sync_speed / 1024.0,
             (unsigned)ctx->last_reported_missing);
}

void mano_session_update_loading(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint64_t now = mano_net_ticks();
    const size_t total = ctx->boot_hash_total > 0U ? ctx->boot_hash_total : 1U;
    const float fraction = (float)ctx->boot_hash_done / (float)total;

    ctx->progress_target = fraction > 1.0F ? 1.0F : fraction;
    ctx->progress_shown += (ctx->progress_target - ctx->progress_shown) * 0.25F;

    if (ctx->wait_status_received) {
        const char *title =
            mano_session_wait_title((mano_accept_wait_t)ctx->waiting_reason);

        (void)mano_net_str_set(&ctx->loading_title, title, strlen(title));
    }

    (void)now;
}

void mano_session_update_speed(mano_session_t *session, uint64_t now) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->speed_ticks == 0ULL) {
        ctx->speed_ticks = now;
        return;
    }

    if (now - ctx->speed_ticks >= 1000ULL) {
        ctx->sync_speed =
            (float)(ctx->speed_received_bytes + ctx->speed_sent_bytes) /
            (float)(now - ctx->speed_ticks) * 1000.0F;

        ctx->speed_ticks = now;
        ctx->speed_received_bytes = 0ULL;
        ctx->speed_sent_bytes = 0ULL;
    }
}

void mano_session_note_voice_failure(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    (void)mano_net_str_set(&ctx->loading_error, "voice synthesis failed", 22U);
}
