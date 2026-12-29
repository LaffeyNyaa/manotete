#include "manotete/game/net/bot_context_trim.h"

#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_limits.h"

size_t mano_bot_context_entry_bytes(const mano_bot_context_entry_t *entry) {
    if (entry == NULL) {
        return 0U;
    }

    return sizeof(*entry) +
           (entry->speaker != NULL ? strlen(entry->speaker) : 0U) +
           (entry->text != NULL ? strlen(entry->text) : 0U);
}

void mano_bot_context_trim(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    size_t bytes = 0U;

    for (size_t index = 0U; index < bot->context.count; ++index) {
        bytes += mano_bot_context_entry_bytes(&bot->context.items[index]);
    }

    size_t first = 0U;

    while (bytes > MANO_BOT_CONTEXT_BYTES && first < bot->context.count &&
           bot->context.items[first].ordinal <= bot->folded_ordinal) {
        bytes -= mano_bot_context_entry_bytes(&bot->context.items[first]);
        ++first;
    }

    if (first == 0U) {
        return;
    }

    for (size_t index = 0U; index < first; ++index) {
        free(bot->context.items[index].speaker);
        free(bot->context.items[index].text);
    }

    for (size_t index = first; index < bot->context.count; ++index) {
        bot->context.items[index - first] = bot->context.items[index];
    }

    bot->context.count -= first;
}
