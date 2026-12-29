#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"

void mano_bot_brain_prepare(mano_server_bot_t *bot, const char *provider,
                            const char *model, const char *key) {
    if (bot == NULL) {
        return;
    }

    /* The provider credentials are stored on the controller, not on the POD
       bot; the chat client itself is owned by the bot's opaque slot. */
    (void)provider;
    (void)model;
    (void)key;

    const char *name = bot->character_name != NULL ? bot->character_name : "";
    const char *persona = bot->persona != NULL ? bot->persona : "";
    const char *background = bot->background != NULL ? bot->background : "";

    char *prompt =
        mano_bot_system_prompt(name, strlen(name), persona, strlen(persona),
                               (mano_gender_kind_t)bot->character.gender,
                               background, strlen(background));

    mano_net_str_list_destroy(bot->messages.items, bot->messages.count);
    bot->messages.items = NULL;
    bot->messages.count = 0U;
    bot->messages.capacity = 0U;

    if (prompt != NULL) {
        MANO_NET_LIST_PUSH(&bot->messages, prompt);
    }

    /* Entries fed before the persona arrived stay unfolded so the first update
       replays them after the fresh system prompt. */
    bot->folded_ordinal = 0U;
    bot->context_tokens = 0U;
    bot->cache_permille = 0U;
    bot->compression_failures = 0U;
    mano_bot_call_result_destroy(bot->pending);
    bot->pending = NULL;
    bot->call_running = false;
    bot->next_call_ticks = mano_net_ticks() + MANO_BOT_CALL_INTERVAL_MS;
    mano_bot_reset_voice_wait(bot);
}

void mano_bot_brain_detach(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    mano_bot_call_result_destroy(bot->pending);
    bot->pending = NULL;
    bot->call_running = false;

    mano_net_str_list_destroy(bot->messages.items, bot->messages.count);
    bot->messages.items = NULL;
    bot->messages.count = 0U;
    bot->messages.capacity = 0U;
}
