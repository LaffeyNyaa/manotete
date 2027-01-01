#include "manotete/game/net/session_loading.h"

#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_voice.h"
#include "manotete/game/text/utf8.h"

#define MANO_LOADING_DETAIL_CAPACITY (MANO_NET_REASON_CAPACITY * 2U)
#define MANO_LOADING_VOICE_ESTIMATE_MS 60000ULL
#define MANO_LOADING_PROGRESS_RATE 6.0F

static const char *loading_tr(const char *key) {
    const char *text = mano_locale_tr(mano_locale_instance(), key, strlen(key));
    return text != NULL ? text : key;
}

/// Copies `text` into `out`, stepping back off a split UTF-8 sequence when it
/// does not fit. The detail line carries names other machines supplied.
static void loading_store_line(char *out, size_t capacity, const char *text) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    if (text == NULL) {
        out[0] = '\0';
        return;
    }

    const size_t length =
        mano_text_utf8_prefix_length(text, strlen(text), capacity - 1U);

    memcpy(out, text, length);
    out[length] = '\0';
}

/// Formats a localized template into `out` and releases the rendered text.
static void loading_format(char *out, size_t capacity, const char *key, ...) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    out[0] = '\0';

    va_list args;
    va_start(args, key);
    mano_text_result_t rendered =
        mano_locale_format_va(mano_locale_instance(), key, args);
    va_end(args);

    if (rendered.status == MANO_OK && rendered.text != NULL) {
        loading_store_line(out, capacity, rendered.text);
    }

    free(rendered.text);
}

static const char *loading_key(const char *key) { return loading_tr(key); }

static void loading_voice_progress_text(const mano_voice_prep_state_t *prep,
                                        const char **title, char *detail,
                                        size_t capacity) {
    *title = "loadingVoiceClone";
    loading_format(detail, capacity, "loadingVoiceCloneDetail",
                   (size_t)prep->done, (size_t)prep->total);
}

const char *mano_session_wait_title(mano_accept_wait_t reason) {
    switch (reason) {
    case MANO_ACCEPT_WAIT_READY:
        return "netWaitReady";
    case MANO_ACCEPT_WAIT_RESOURCES:
        return "netWaitResources";
    case MANO_ACCEPT_WAIT_UPLOADS:
        return "netWaitUploads";
    case MANO_ACCEPT_WAIT_VOICE_ROLE:
        return "netWaitVoiceRole";
    case MANO_ACCEPT_WAIT_NONE:
    case MANO_ACCEPT_WAIT_VOICE_PRINT:
    default:
        return "netEnteringRoom";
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

    if (ctx->room != NULL && ctx->wait_player != ctx->room->self_id) {
        const mano_play_player_t *player = NULL;

        for (size_t index = 0U; index < ctx->room->players.count; ++index) {
            if (ctx->room->players.items[index].info.id == ctx->wait_player) {
                player = &ctx->room->players.items[index];
                break;
            }
        }

        if (player != NULL) {
            const char *name = player->info.nickname;

            if (name != NULL && name[0] != '\0') {
                loading_format(out, capacity, "netWaitPlayer", name);
                return;
            }
        }
    }

    if ((mano_accept_wait_t)ctx->waiting_reason == MANO_ACCEPT_WAIT_RESOURCES &&
        ctx->wait_missing > 0U) {
        loading_format(out, capacity, "netWaitMissing",
                       (unsigned)ctx->wait_missing);
    }
}

static bool loading_sync_transfer_active(const mano_session_context_t *ctx) {
    if (ctx->resources != NULL &&
        mano_resource_store_first_downloading(
            (const mano_resource_store_t *)ctx->resources) >= 0) {
        return true;
    }

    return ctx->upload_data != NULL && ctx->upload_data_size > 0U;
}

static const char *loading_sync_asset_label(const mano_session_context_t *ctx) {
    if (ctx->resources != NULL) {
        const int index = mano_resource_store_first_downloading(
            (const mano_resource_store_t *)ctx->resources);

        if (index >= 0) {
            const mano_resource_entry_t *entry = mano_resource_store_at(
                (const mano_resource_store_t *)ctx->resources, (size_t)index);

            if (entry != NULL) {
                const bool character =
                    entry->kind == MANO_RESOURCE_CHARACTER_JSON ||
                    entry->kind == MANO_RESOURCE_CHARACTER_SPRITE ||
                    entry->kind == MANO_RESOURCE_CHARACTER_VOICE ||
                    entry->kind == MANO_RESOURCE_CHARACTER_PRESET_VOICE;

                return character ? "netSyncCharacterAssets"
                                 : "netSyncMapAssets";
            }
        }
    }

    return "loadingSyncResources";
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

    uint64_t available = 0U;
    uint64_t total = 0U;

    const int downloading =
        ctx->resources != NULL
            ? mano_resource_store_first_downloading(
                  (const mano_resource_store_t *)ctx->resources)
            : -1;

    if (downloading >= 0) {
        available = mano_resource_store_received_bytes(
            (const mano_resource_store_t *)ctx->resources);
        total = mano_resource_store_total_bytes(
            (const mano_resource_store_t *)ctx->resources);
    } else {
        const uint64_t sent = (uint64_t)ctx->upload_index * MANO_CHUNK_SIZE;

        available = sent < (uint64_t)ctx->upload_data_size
                        ? sent
                        : (uint64_t)ctx->upload_data_size;
        total = (uint64_t)ctx->upload_data_size;
    }

    const char *label = loading_tr(loading_sync_asset_label(ctx));
    char line[MANO_LOADING_DETAIL_CAPACITY];

    line[0] = '\0';
    loading_format(line, sizeof(line), "netSyncStats", label,
                   (double)ctx->sync_speed,
                   (double)((float)available / 1048576.0F),
                   (double)((float)total / 1048576.0F));
    loading_store_line(out, capacity, line);
}

static float loading_boot_progress(const mano_session_t *session,
                                   const mano_session_context_t *ctx,
                                   uint64_t now) {
    switch ((mano_session_boot_step_t)ctx->boot) {
    case MANO_SESSION_BOOT_BIND_SERVER:
        return 0.02F;

    case MANO_SESSION_BOOT_PREPARE_ROLES: {
        if (ctx->boot_hash_total == 0U) {
            return 0.10F;
        }

        float fraction =
            (float)ctx->boot_hash_done / (float)ctx->boot_hash_total;

        if (fraction > 1.0F) {
            fraction = 1.0F;
        }

        return 0.03F + (0.07F * fraction);
    }

    case MANO_SESSION_BOOT_CONNECT:
        return 0.12F;

    case MANO_SESSION_BOOT_WAIT_READY: {
        if (ctx->voice != NULL && ctx->voice_started != 0ULL &&
            mano_asset_voice_state((const mano_asset_voice_t *)ctx->voice) ==
                MANO_ASSET_VOICE_STATE_LOADING) {
            const uint64_t elapsed =
                now > ctx->voice_started ? now - ctx->voice_started : 0ULL;

            double crawl =
                (double)elapsed / (double)MANO_LOADING_VOICE_ESTIMATE_MS;

            if (crawl > 0.95) {
                crawl = 0.95;
            }

            return 0.30F + (0.08F * (float)crawl);
        }

        return 0.15F;
    }

    case MANO_SESSION_BOOT_VOICE_CLONE: {
        const mano_voice_prep_state_t progress =
            mano_session_voice_prep_progress(session);

        if (progress.total == 0U) {
            return 0.40F;
        }

        float fraction = (float)progress.done / (float)progress.total;

        if (fraction > 1.0F) {
            fraction = 1.0F;
        }

        return 0.38F + (0.02F * fraction);
    }

    case MANO_SESSION_BOOT_DONE:
        return 0.40F;
    }

    return 0.02F;
}

static const char *loading_boot_detail_key(const mano_session_context_t *ctx) {
    if (ctx->host && ctx->voice != NULL &&
        mano_asset_voice_state((const mano_asset_voice_t *)ctx->voice) ==
            MANO_ASSET_VOICE_STATE_LOADING) {
        return "netLoadingTranslateModel";
    }

    switch ((mano_session_boot_step_t)ctx->boot) {
    case MANO_SESSION_BOOT_BIND_SERVER:
        return "netBindingPort";
    case MANO_SESSION_BOOT_PREPARE_ROLES:
        return "netPreparingRoom";
    case MANO_SESSION_BOOT_CONNECT:
    case MANO_SESSION_BOOT_WAIT_READY:
    case MANO_SESSION_BOOT_VOICE_CLONE:
    case MANO_SESSION_BOOT_DONE:
    default:
        return "netWaitingServer";
    }
}

static float loading_load_phase_target(const mano_session_context_t *ctx,
                                       uint32_t pending) {
    if (pending > 0U) {
        return 0.97F;
    }

    const float fraction = ctx->load_tasks > 0U
                               ? (float)ctx->load_task / (float)ctx->load_tasks
                               : 1.0F;

    return 0.78F + (0.20F * fraction);
}

static const char *loading_load_phase_key(const mano_session_context_t *ctx,
                                          uint32_t pending) {
    if (pending > 0U) {
        return "netUploadingTextures";
    }

    if (ctx->load_task == 0U) {
        return "netReadingMaps";
    }

    return "netReadingCharacters";
}

static void loading_wait_progress(mano_session_t *session,
                                  mano_session_context_t *ctx,
                                  const char **title, char *detail,
                                  size_t capacity) {
    const bool entering =
        !ctx->wait_status_received ||
        (mano_accept_wait_t)ctx->waiting_reason == MANO_ACCEPT_WAIT_NONE ||
        ((mano_accept_wait_t)ctx->waiting_reason == MANO_ACCEPT_WAIT_READY &&
         ctx->room != NULL && ctx->wait_player == ctx->room->self_id);

    if (entering) {
        *title = "netEnteringRoom";
    } else {
        *title =
            mano_session_wait_title((mano_accept_wait_t)ctx->waiting_reason);
        mano_session_wait_detail(session, detail, capacity);
    }

    if (!loading_sync_transfer_active(ctx)) {
        return;
    }

    char sync_detail[MANO_LOADING_DETAIL_CAPACITY];

    sync_detail[0] = '\0';
    mano_session_format_sync_stats(session, sync_detail, sizeof(sync_detail));
    (void)mano_net_str_set(&ctx->loading_sync_detail, sync_detail,
                           strlen(sync_detail));
}

void mano_session_update_loading(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint64_t now = mano_net_ticks();

    mano_net_str_clear(&ctx->loading_sync_detail);

    float target = 0.0F;
    const char *title_key = "loadingTitle";
    char detail[MANO_LOADING_DETAIL_CAPACITY];

    detail[0] = '\0';

    switch ((mano_session_loading_phase_t)ctx->loading_step) {
    case MANO_SESSION_LOADING_START_SERVER:
        target = loading_boot_progress(session, ctx, now);

        if ((mano_session_boot_step_t)ctx->boot ==
            MANO_SESSION_BOOT_VOICE_CLONE) {
            const mano_voice_prep_state_t prep =
                mano_session_voice_prep_progress(session);

            loading_voice_progress_text(&prep, &title_key, detail,
                                        sizeof(detail));
            break;
        }

        title_key = "loadingStartServer";
        loading_store_line(detail, sizeof(detail),
                           loading_tr(loading_boot_detail_key(ctx)));
        break;

    case MANO_SESSION_LOADING_SYNC: {
        uint64_t total = 0U;
        uint64_t available = 0U;

        if (ctx->resources != NULL) {
            total = mano_resource_store_total_bytes(
                (const mano_resource_store_t *)ctx->resources);
            available = mano_resource_store_received_bytes(
                (const mano_resource_store_t *)ctx->resources);
        }

        const float fraction =
            total > 0U ? (float)((double)available / (double)total) : 1.0F;

        target = 0.40F + (0.35F * fraction);
        title_key = "loadingSyncResources";
        mano_session_format_sync_stats(session, detail, sizeof(detail));

        const uint32_t missing =
            ctx->resources != NULL
                ? mano_resource_store_missing_count(
                      (const mano_resource_store_t *)ctx->resources)
                : 0U;

        if (ctx->catalog_complete && missing == 0U) {
            target = 0.75F;
            loading_store_line(detail, sizeof(detail),
                               loading_tr("netSyncDone"));
        }

        break;
    }

    case MANO_SESSION_LOADING_LOAD: {
        uint32_t pending = 0U;

        if (ctx->game != NULL) {
            const mano_asset_cache_t *assets =
                mano_game_assets((const mano_game_t *)ctx->game);

            if (assets != NULL) {
                pending = mano_asset_cache_pending(assets);
            }
        }

        target = loading_load_phase_target(ctx, pending);
        title_key = "loadingLoadResources";
        loading_store_line(detail, sizeof(detail),
                           loading_tr(loading_load_phase_key(ctx, pending)));
        break;
    }

    case MANO_SESSION_LOADING_VOICE_CLONE: {
        const mano_voice_prep_state_t prep =
            mano_session_voice_prep_progress(session);

        const float fraction =
            prep.total > 0U ? (float)prep.done / (float)prep.total : 1.0F;

        target = 0.97F + (0.02F * fraction);
        loading_voice_progress_text(&prep, &title_key, detail, sizeof(detail));
        break;
    }

    case MANO_SESSION_LOADING_WAIT:
        target = 0.99F;
        loading_wait_progress(session, ctx, &title_key, detail, sizeof(detail));
        break;
    }

    if (target < 0.0F) {
        target = 0.0F;
    }

    if (target > 1.0F) {
        target = 1.0F;
    }

    ctx->progress_target = target;
    (void)mano_net_str_set(&ctx->loading_title, loading_key(title_key),
                           strlen(loading_key(title_key)));
    (void)mano_net_str_set(&ctx->loading_detail, detail, strlen(detail));

    mano_net_str_clear(&ctx->loading_error);
    mano_session_note_voice_failure(session);

    float step = ctx->delta_time * MANO_LOADING_PROGRESS_RATE;

    if (step > 1.0F) {
        step = 1.0F;
    }

    ctx->progress_shown += (ctx->progress_target - ctx->progress_shown) * step;

    if (fabsf(ctx->progress_target - ctx->progress_shown) < 0.002F) {
        ctx->progress_shown = ctx->progress_target;
    }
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

    const uint64_t elapsed = now - ctx->speed_ticks;

    if (elapsed < 1000ULL) {
        return;
    }

    const bool receiving =
        (ctx->resources != NULL &&
         mano_resource_store_first_downloading(
             (const mano_resource_store_t *)ctx->resources) >= 0) ||
        ctx->speed_received_bytes > 0ULL;

    const uint64_t bytes =
        receiving ? ctx->speed_received_bytes : ctx->speed_sent_bytes;

    // The loading line prints MB/s, so the one-second window is scaled here
    // instead of at the call site.
    ctx->sync_speed =
        (float)((double)bytes * 1000.0 / (double)elapsed) / 1048576.0F;

    ctx->speed_received_bytes = 0ULL;
    ctx->speed_sent_bytes = 0ULL;
    ctx->speed_ticks = now;
}

void mano_session_note_voice_failure(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    const bool in_voice_phase =
        (mano_session_loading_phase_t)ctx->loading_step ==
            MANO_SESSION_LOADING_VOICE_CLONE ||
        ((mano_session_loading_phase_t)ctx->loading_step ==
             MANO_SESSION_LOADING_START_SERVER &&
         (mano_session_boot_step_t)ctx->boot == MANO_SESSION_BOOT_VOICE_CLONE);

    if (!in_voice_phase || ctx->voice == NULL) {
        return;
    }

    const size_t failures =
        mano_asset_voice_failure_count((const mano_asset_voice_t *)ctx->voice);

    if (failures == 0U) {
        return;
    }

    const char *reason =
        mano_asset_voice_failure((const mano_asset_voice_t *)ctx->voice);
    char line[MANO_LOADING_DETAIL_CAPACITY];

    line[0] = '\0';

    if (reason == NULL || reason[0] == '\0') {
        loading_format(line, sizeof(line), "loadingVoiceFailed",
                       (unsigned long long)failures);
    } else {
        loading_format(line, sizeof(line), "loadingVoiceFailedReason",
                       (unsigned long long)failures, reason);
    }

    (void)mano_net_str_set(&ctx->loading_error, line, strlen(line));
}
