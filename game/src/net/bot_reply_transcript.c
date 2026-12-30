#include "manotete/game/net/bot_reply_transcript.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/online/chat.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_context.h"

void mano_bot_record_usage(mano_server_bot_t *bot,
                           const mano_chat_usage_t *usage) {
    if (bot == NULL || usage == NULL) {
        return;
    }

    bot->context_tokens =
        usage->prompt_tokens != 0U ? usage->prompt_tokens : usage->total_tokens;

    bot->cache_permille =
        usage->has_cached_tokens
            ? (uint32_t)((uint64_t)usage->cached_tokens * 1000ULL /
                         (usage->prompt_tokens != 0U ? usage->prompt_tokens
                                                     : 1U))
            : 0U;
}

void mano_bot_release_call_result(mano_bot_call_result_t *result) {
    if (result == NULL) {
        return;
    }

    mano_chat_completion_destroy(&result->result);
    mano_net_str_clear(&result->error);
}

void mano_bot_call_result_destroy(mano_bot_call_result_t *result) {
    if (result == NULL) {
        return;
    }

    if (atomic_fetch_sub_explicit(&result->refs, 1, memory_order_acq_rel) > 1) {
        return;
    }

    mano_bot_release_call_result(result);
    free(result);
}

size_t mano_bot_open_reply(mano_server_bot_t *bot,
                           const mano_bot_call_result_t *result,
                           const char *reply_text, size_t reply_size) {
    if (bot == NULL) {
        return 0U;
    }

    mano_bot_fold_entries(bot);
    const size_t assistant_index = bot->messages.count;

    const mano_chat_tool_call_list_t *calls =
        result != NULL ? &result->result.tool_calls : NULL;

    if (!mano_bot_message_list_push_calls(&bot->messages,
                                          reply_text != NULL ? reply_text : "",
                                          reply_text != NULL ? reply_size : 0U,
                                          calls != NULL ? calls->items : NULL,
                                          calls != NULL ? calls->count : 0U)) {
        return bot->messages.count;
    }

    return assistant_index;
}

void mano_bot_drop_refused_reply(mano_server_bot_t *bot,
                                 size_t assistant_index) {
    if (bot == NULL || assistant_index >= bot->messages.count) {
        return;
    }

    mano_bot_message_t *message = &bot->messages.items[assistant_index];

    if (message->tool_calls.count == 0U) {
        free(message->content);
        free(message->tool_call_id);
        mano_chat_tool_call_list_destroy(&message->tool_calls);

        for (size_t index = assistant_index + 1U; index < bot->messages.count;
             ++index) {
            bot->messages.items[index - 1U] = bot->messages.items[index];
        }

        --bot->messages.count;
    } else {
        free(message->content);
        message->content = mano_net_str_dup("", 0U);
    }

    if (bot->context.count != 0U) {
        const mano_bot_context_entry_t *last =
            &bot->context.items[bot->context.count - 1U];

        if (last->kind == MANO_BOT_ENTRY_KIND_REPLY) {
            free(last->speaker);
            free(last->text);
            --bot->context.count;
        }
    }
}

void mano_bot_note_compression_failure(mano_server_bot_t *bot,
                                       const char *system_prompt,
                                       size_t system_size) {
    if (bot == NULL) {
        return;
    }

    ++bot->compression_failures;

    if (bot->compression_failures < 2U) {
        return;
    }

    mano_bot_message_list_destroy(&bot->messages);

    (void)mano_bot_message_list_push(&bot->messages, MANO_BOT_ROLE_SYSTEM,
                                     system_prompt != NULL ? system_prompt : "",
                                     system_prompt != NULL ? system_size : 0U,
                                     NULL, 0U);

    // The watermark stays where the last fold left it: the lines heard while
    // compression ran are still unfolded and must be handed to the rebuild.
    bot->context_tokens = 0U;
    bot->compression_failures = 0U;
}
