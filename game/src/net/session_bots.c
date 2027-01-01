#include "manotete/game/net/session_bots.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/library_character.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_resources.h"

#define MANO_SESSION_BOT_LOG_LIMIT 2000U
#define MANO_SESSION_BOT_HISTORY_PAGE 20U

static size_t mano_session_bot_find(const mano_bot_info_list_t *list,
                                    uint32_t player_id) {
    for (size_t index = 0U; index < list->count; ++index) {
        if (list->items[index].player_id == player_id) {
            return index;
        }
    }

    return list->count;
}

static void mano_session_bot_clear_log(mano_bot_log_list_t *list,
                                       uint32_t player_id) {
    for (size_t index = list->count; index > 0U; --index) {
        mano_bot_log_entry_t *entry = &list->items[index - 1U];

        if (entry->player_id == player_id) {
            free(entry->speaker);
            free(entry->text);
            MANO_NET_LIST_REMOVE_AT(list, index - 1U);
        }
    }
}

void mano_session_bot_apply_list(mano_session_t *session, const void *data,
                                 size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_bot_list_t *list = (const mano_message_bot_list_t *)data;
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    for (size_t index = 0U; index < ctx->bots.count; ++index) {
        free(ctx->bots.items[index].character_name);
    }

    MANO_NET_LIST_RESET(&ctx->bots);

    const uint32_t count =
        list->count < MANO_MAX_PLAYERS ? list->count : MANO_MAX_PLAYERS;

    for (uint32_t index = 0U; index < count; ++index) {
        const mano_message_bot_state_t *src = &list->bots[index];

        if (src->status > (uint8_t)MANO_BOT_STATUS_REMOVED) {
            continue;
        }

        const size_t name_size =
            mano_text_length(src->character_name, sizeof(src->character_name));

        char *name = mano_net_str_dup(src->character_name, name_size);

        if (name == NULL) {
            continue;
        }

        mano_bot_info_t row;
        memset(&row, 0, sizeof(row));
        row.player_id = src->player_id;
        row.status = src->status;
        row.context_tokens = src->context_tokens;
        row.cache_permille = src->cache_permille;
        row.character_name = name;
        row.log_complete = false;
        MANO_NET_LIST_PUSH(&ctx->bots, row);
    }
}

void mano_session_bot_apply_state(mano_session_t *session, const void *data,
                                  size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_bot_state_t *src =
        (const mano_message_bot_state_t *)data;

    if (src->status > (uint8_t)MANO_BOT_STATUS_REMOVED) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    const size_t found = mano_session_bot_find(&ctx->bots, src->player_id);

    if (src->status == (uint8_t)MANO_BOT_STATUS_REMOVED) {
        if (found < ctx->bots.count) {
            free(ctx->bots.items[found].character_name);
            MANO_NET_LIST_REMOVE_AT(&ctx->bots, found);
        }

        mano_session_bot_clear_log(&ctx->bot_log, src->player_id);
        return;
    }

    char *name = mano_net_str_dup(
        src->character_name,
        mano_text_length(src->character_name, sizeof(src->character_name)));

    if (name == NULL) {
        return;
    }

    if (found >= ctx->bots.count) {
        mano_bot_info_t row;
        memset(&row, 0, sizeof(row));
        row.player_id = src->player_id;
        MANO_NET_LIST_PUSH(&ctx->bots, row);
    }

    mano_bot_info_t *row =
        &ctx->bots
             .items[found < ctx->bots.count ? found : ctx->bots.count - 1U];

    free(row->character_name);
    row->status = src->status;
    row->context_tokens = src->context_tokens;
    row->cache_permille = src->cache_permille;
    row->character_name = name;
}

void mano_session_bot_apply_entry(mano_session_t *session, const void *data,
                                  size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_bot_entry_t *src =
        (const mano_message_bot_entry_t *)data;

    if (src->kind > (uint8_t)MANO_BOT_ENTRY_KIND_OBSERVED) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    char *speaker = mano_net_str_dup(
        src->speaker, mano_text_length(src->speaker, sizeof(src->speaker)));

    char *text = mano_net_str_dup(
        src->text, mano_text_length(src->text, sizeof(src->text)));

    if (speaker == NULL || text == NULL) {
        free(speaker);
        free(text);
        return;
    }

    if (ctx->bot_log.count >= MANO_SESSION_BOT_LOG_LIMIT) {
        free(ctx->bot_log.items[0].speaker);
        free(ctx->bot_log.items[0].text);
        MANO_NET_LIST_REMOVE_AT(&ctx->bot_log, 0U);
    }

    mano_bot_log_entry_t line;
    memset(&line, 0, sizeof(line));
    line.player_id = src->player_id;
    line.ordinal = src->ordinal;
    line.kind = src->kind;
    line.speaker = speaker;
    line.text = text;
    MANO_NET_LIST_PUSH(&ctx->bot_log, line);
}

void mano_session_bot_apply_result(mano_session_t *session, const void *data,
                                   size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_bot_result_t *result =
        (const mano_message_bot_result_t *)data;

    if (result->reason > (uint8_t)MANO_BOT_ADD_REASON_NOTADMIN) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->bot_result_seen = true;

    if (result->ok != 0U) {
        ctx->bot_result = (uint8_t)MANO_BOT_ADD_REASON_NONE;
        mano_session_bot_offer_character(session);
    } else {
        ctx->bot_result = result->reason;
        mano_net_str_clear(&ctx->bot_offer_pending);
    }
}

void mano_session_bot_offer_character(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->bot_offer_pending == NULL ||
        ctx->bot_offer_pending[0] == '\0') {
        return;
    }

    const size_t id_size = strlen(ctx->bot_offer_pending);
    const mano_character_t *character = NULL;

    if (mano_library_character(ctx->game, ctx->bot_offer_pending, id_size,
                               &character) != MANO_OK ||
        character == NULL) {
        mano_net_str_clear(&ctx->bot_offer_pending);
        return;
    }

    (void)character;
    mano_net_str_clear(&ctx->bot_offer_pending);
    mano_session_resources_offer_character(session);
}

void mano_session_bot_pump(mano_session_t *session) {
    (void)session;
    // Bot info and conversation entries live directly in the shared context,
    // so the admin window reads them without a separate handoff queue.
}
