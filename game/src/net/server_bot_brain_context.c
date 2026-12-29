#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_context_trim.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"

static void mano_bot_flush_lines(mano_server_bot_t *bot, char **lines) {
    if (*lines == NULL || (*lines)[0] == '\0') {
        return;
    }

    MANO_NET_LIST_PUSH(&bot->messages, *lines);
    *lines = NULL;
}

void mano_bot_fold_entries(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    char *lines = NULL;

    for (size_t index = 0U; index < bot->context.count; ++index) {
        const mano_bot_context_entry_t *entry = &bot->context.items[index];

        if (entry->ordinal <= bot->folded_ordinal) {
            continue;
        }

        char *line = NULL;

        switch ((mano_bot_entry_kind_t)entry->kind) {
        case MANO_BOT_ENTRY_KIND_HEARD:
            line = mano_bot_heard_text(
                entry->speaker,
                entry->speaker != NULL ? strlen(entry->speaker) : 0U,
                entry->text, entry->text != NULL ? strlen(entry->text) : 0U);

            break;

        case MANO_BOT_ENTRY_KIND_SITUATIONAL:
        case MANO_BOT_ENTRY_KIND_OBSERVED:
            line = mano_net_str_dup(
                entry->text, entry->text != NULL ? strlen(entry->text) : 0U);

            break;

        case MANO_BOT_ENTRY_KIND_NOTICE:
            if (entry->text != NULL &&
                (strcmp(entry->text, "botsNoticeNobody") == 0)) {
                line = mano_net_str_dup(
                    "Your utterance was not spoken: nobody can hear it.", 53U);
            } else if (entry->text != NULL &&
                       strcmp(entry->text, "botsNoticeRefused") == 0) {
                line = mano_net_str_dup(
                    "Your utterance was refused by the room's moderation and "
                    "was not spoken.",
                    75U);
            }

            break;

        case MANO_BOT_ENTRY_KIND_REPLY:
            mano_bot_flush_lines(bot, &lines);

            MANO_NET_LIST_PUSH(
                &bot->messages,
                mano_net_str_dup(entry->text, entry->text != NULL
                                                  ? strlen(entry->text)
                                                  : 0U));

            continue;

        default:
            continue;
        }

        if (line == NULL || line[0] == '\0') {
            free(line);
            continue;
        }

        if (lines != NULL) {
            const size_t old_size = strlen(lines);
            const size_t line_size = strlen(line);
            char *joined = malloc(old_size + 1U + line_size + 1U);

            if (joined != NULL) {
                memcpy(joined, lines, old_size);
                joined[old_size] = '\n';
                memcpy(joined + old_size + 1U, line, line_size + 1U);
                free(lines);
                lines = joined;
            }

            free(line);
        } else {
            lines = line;
        }
    }

    mano_bot_flush_lines(bot, &lines);
    bot->folded_ordinal = bot->next_ordinal > 0U ? bot->next_ordinal - 1U : 0U;
    mano_bot_context_trim(bot);
}

void mano_bot_cap_unfolded(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    size_t unfolded = bot->context.count;

    while (unfolded > 0U &&
           bot->context.items[unfolded - 1U].ordinal > bot->folded_ordinal) {
        --unfolded;
    }

    size_t bytes = 0U;

    for (size_t index = unfolded; index < bot->context.count; ++index) {
        bytes += mano_bot_context_entry_bytes(&bot->context.items[index]);
    }

    if (bytes <= MANO_BOT_UNFOLDED_BYTES) {
        return;
    }

    /* A fold only appends plain messages, so it must not land between an
       assistant message carrying tool calls and the tool results answering it,
       nor restate a reply whose traffic is still arriving. */
    if (bot->context.count > 0U) {
        const uint8_t tail = bot->context.items[bot->context.count - 1U].kind;

        if (tail == MANO_BOT_ENTRY_KIND_TOOLCALL ||
            tail == MANO_BOT_ENTRY_KIND_TOOLRESULT ||
            tail == MANO_BOT_ENTRY_KIND_REPLY) {
            return;
        }
    }

    mano_bot_fold_entries(bot);
}
