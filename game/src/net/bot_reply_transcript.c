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

    if (reply_text != NULL && reply_size != 0U) {
        char *line = mano_net_str_dup(reply_text, reply_size);

        if (line != NULL) {
            MANO_NET_LIST_PUSH(&bot->messages, line);
        }
    } else {
        MANO_NET_LIST_PUSH(&bot->messages, mano_net_str_dup("", 0U));
    }

    if (result != NULL) {
        for (size_t index = 0U; index < result->result.tool_calls.count;
             ++index) {
            const mano_chat_tool_call_t *call =
                &result->result.tool_calls.items[index];

            char *rendered = NULL;
            size_t rendered_size = 0U;

            if (call->name != NULL) {
                rendered_size = call->name != NULL ? strlen(call->name) : 0U;
            }

            if (call->arguments != NULL) {
                rendered_size += 3U + strlen(call->arguments);
            }

            rendered = malloc(rendered_size + 1U);

            if (rendered != NULL) {
                size_t used = 0U;

                if (call->name != NULL) {
                    const size_t name_size = strlen(call->name);
                    memcpy(rendered, call->name, name_size);
                    used = name_size;
                }

                if (call->arguments != NULL) {
                    rendered[used++] = '(';
                    const size_t arg_size = strlen(call->arguments);
                    memcpy(rendered + used, call->arguments, arg_size);
                    used += arg_size;
                    rendered[used++] = ')';
                }

                rendered[used] = '\0';
                MANO_NET_LIST_PUSH(&bot->messages, rendered);
            }
        }
    }

    return assistant_index;
}

void mano_bot_drop_refused_reply(mano_server_bot_t *bot,
                                 size_t assistant_index) {
    if (bot == NULL || assistant_index >= bot->messages.count) {
        return;
    }

    free(bot->messages.items[assistant_index]);
    MANO_NET_LIST_REMOVE_AT(&bot->messages, assistant_index);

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

    for (size_t index = 0U; index < bot->messages.count; ++index) {
        free(bot->messages.items[index]);
    }

    MANO_NET_LIST_RESET(&bot->messages);

    MANO_NET_LIST_PUSH(
        &bot->messages,
        mano_net_str_dup(system_prompt != NULL ? system_prompt : "",
                         system_size));

    // The watermark stays where the last fold left it: the lines heard while
    // compression ran are still unfolded and must be handed to the rebuild.
    bot->context_tokens = 0U;
    bot->compression_failures = 0U;
}
