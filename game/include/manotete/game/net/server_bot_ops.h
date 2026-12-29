#ifndef MANO_GAME_NET_SERVER_BOT_OPS_H
#define MANO_GAME_NET_SERVER_BOT_OPS_H

#include <stddef.h>

#include "manotete/game/net/server_bots.h"

/// Prepares a bot's chat client and brain state for its first call.
void mano_bot_brain_prepare(mano_server_bot_t *bot, const char *provider,
                            const char *model, const char *key);

/// Detaches a bot's pending model call so a late worker completion cannot touch
/// a freed room.
void mano_bot_brain_detach(mano_server_bot_t *bot);

/// Folds all unfolded context entries into the provider transcript.
void mano_bot_fold_entries(mano_server_bot_t *bot);

/// Bounds the retained unfolded tail to its byte budget.
void mano_bot_cap_unfolded(mano_server_bot_t *bot);

/// Clears the bot's outstanding voice waits, used when it re-syncs.
void mano_bot_reset_voice_wait(mano_server_bot_t *bot);

/// Refreshes the bot's identity from its role and character data.
void mano_bot_refresh_identity(mano_server_bot_t *bot);

/// Logs a model call failure in the room's language-neutral diagnostic form.
void mano_bot_log_call_failure(const mano_server_bot_t *bot, const char *error,
                               size_t error_size);

#endif // MANO_GAME_NET_SERVER_BOT_OPS_H
