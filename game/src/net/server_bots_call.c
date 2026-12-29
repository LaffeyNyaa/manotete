#include "manotete/game/net/server_bots_call.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/online/chat.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_status.h"

bool mano_bot_start_call(mano_server_bots_t *controller,
                         mano_server_bot_t *bot) {
    if (controller == NULL || bot == NULL || bot->call_running) {
        return false;
    }

    bot->pending = calloc(1U, sizeof(*bot->pending));

    if (bot->pending == NULL) {
        return false;
    }

    const char *provider = NULL;
    const char *model = NULL;
    const char *key = NULL;
    mano_server_bots_private_credentials(controller, &provider, &model, &key);
    (void)provider;
    (void)model;
    (void)key;

    if (bot->messages.count == 0U) {
        mano_bot_brain_prepare(bot, provider, model, key);
    }

    bot->call_running = true;
    bot->call_started_ticks = mano_net_ticks();
    bot->status = MANO_BOT_STATUS_THINKING;
    return true;
}

void mano_bot_poll_calls(mano_server_bots_t *controller) {
    if (controller == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U;
         index < mano_server_bots_private_list(controller)->count; ++index) {
        mano_server_bot_t *bot =
            &mano_server_bots_private_list(controller)->items[index];

        if (!bot->call_running || bot->pending == NULL || !bot->pending->done) {
            continue;
        }

        mano_bot_call_result_t *pending = bot->pending;
        bot->pending = NULL;
        bot->call_running = false;
        bot->status = MANO_BOT_STATUS_JOINED;
        bot->next_call_ticks = now + MANO_BOT_CALL_INTERVAL_MS;

        if (pending->failed) {
            mano_bot_log_call_failure(
                bot, pending->error,
                pending->error != NULL ? strlen(pending->error) : 0U);
        } else if (pending->result.content != NULL) {
            mano_bot_apply_reply(controller, bot, NULL);
        }

        mano_bot_call_result_destroy(pending);
    }
}

void mano_bot_apply_reply(mano_server_bots_t *controller,
                          mano_server_bot_t *bot,
                          const mano_bot_action_t *action) {
    if (controller == NULL || bot == NULL || action == NULL) {
        return;
    }

    if (action->speak && action->speech != NULL) {
        const size_t spoken_size =
            mano_bot_spoken_text(action->speech, strlen(action->speech));

        mano_server_bot_push_entry(
            NULL, bot, MANO_BOT_ENTRY_KIND_REPLY, bot->character_name,
            bot->character_name != NULL ? strlen(bot->character_name) : 0U,
            action->speech, spoken_size);
    }

    bot->next_call_ticks = mano_net_ticks() + MANO_BOT_CALL_INTERVAL_MS;
}
