#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_context_trim.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_context.h"

void mano_bot_context_push(mano_server_bot_t *bot, uint8_t kind,
                           const char *speaker, size_t speaker_size,
                           const char *text, size_t text_size) {
    if (bot == NULL) {
        return;
    }

    mano_bot_context_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.kind = kind;
    entry.ordinal = ++bot->next_ordinal;

    entry.speaker =
        speaker != NULL ? mano_net_str_dup(speaker, speaker_size) : NULL;

    entry.text = text != NULL ? mano_net_str_dup(text, text_size) : NULL;

    if ((speaker != NULL && entry.speaker == NULL) ||
        (text != NULL && entry.text == NULL)) {
        free(entry.speaker);
        free(entry.text);
        return;
    }

    MANO_NET_LIST_PUSH(&bot->context, entry);
}

static void flush_lines(mano_server_bot_t *bot, char **lines) {
    if (*lines == NULL || (*lines)[0] == '\0') {
        free(*lines);
        *lines = NULL;
        return;
    }

    const size_t size = strlen(*lines);

    (void)mano_bot_message_list_push(&bot->messages, MANO_BOT_ROLE_USER, *lines,
                                     size, NULL, 0U);

    free(*lines);
    *lines = NULL;
}

static mano_status_t append_line(char **lines, const char *line) {
    const size_t line_size = strlen(line);
    const size_t old_size = *lines != NULL ? strlen(*lines) : 0U;

    char *joined =
        realloc(*lines, old_size + (old_size != 0U ? 1U : 0U) + line_size + 1U);

    if (joined == NULL) {
        return MANO_ERR_IO;
    }

    if (old_size != 0U) {
        joined[old_size] = '\n';
    }

    memcpy(joined + old_size + (old_size != 0U ? 1U : 0U), line,
           line_size + 1U);

    *lines = joined;
    return MANO_OK;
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
                strcmp(entry->text, "botsNoticeNobody") == 0) {
                line = mano_net_str_dup(
                    "Your utterance was not spoken: nobody can hear it.",
                    strlen(
                        "Your utterance was not spoken: nobody can hear it."));
            } else if (entry->text != NULL &&
                       strcmp(entry->text, "botsNoticeRefused") == 0) {
                line = mano_net_str_dup(
                    "Your utterance was refused by the room's moderation and "
                    "was not spoken.",
                    strlen(
                        "Your utterance was refused by the room's moderation "
                        "and was not spoken."));
            }

            break;

        case MANO_BOT_ENTRY_KIND_REPLY:
            flush_lines(bot, &lines);

            (void)mano_bot_message_list_push(
                &bot->messages, MANO_BOT_ROLE_ASSISTANT,
                entry->text != NULL ? entry->text : "",
                entry->text != NULL ? strlen(entry->text) : 0U, NULL, 0U);

            continue;

        default:
            continue;
        }

        if (line == NULL || line[0] == '\0') {
            free(line);
            continue;
        }

        (void)append_line(&lines, line);
        free(line);
    }

    flush_lines(bot, &lines);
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
