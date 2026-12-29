#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"

void mano_bot_reset_voice_wait(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    bot->voice_wait_count = 0U;
    bot->voice_wait_head = 0U;
    bot->voice_wait_after_ticks = 0ULL;
}

void mano_bot_refresh_identity(mano_server_bot_t *bot) {
    if (bot == NULL || !bot->parsed_valid) {
        return;
    }

    const char *name = bot->parsed.name != NULL ? bot->parsed.name : "";
    free(bot->character_name);
    bot->character_name = mano_net_str_dup(name, strlen(name));

    const size_t name_size =
        strnlen(bot->character_name != NULL ? bot->character_name : "",
                sizeof(bot->info.character_name) - 1U);

    memset(bot->info.character_name, 0, sizeof(bot->info.character_name));

    if (bot->character_name != NULL) {
        memcpy(bot->info.character_name, bot->character_name, name_size);
    }

    memcpy(bot->info.color, bot->parsed.color, sizeof(bot->info.color));
    bot->info.id = bot->player_id;
    bot->info.bot = 1U;
}

void mano_bot_log_call_failure(const mano_server_bot_t *bot, const char *error,
                               size_t error_size) {
    const char *name =
        bot != NULL && bot->character_name != NULL ? bot->character_name : "";

    if (error == NULL) {
        error_size = 0U;
    }

    char *reason = malloc(error_size + 1U);

    if (reason == NULL) {
        return;
    }

    memcpy(reason, error, error_size);
    reason[error_size] = '\0';

    mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logBotsCallFailed", name,
                          reason);

    free(reason);
}
