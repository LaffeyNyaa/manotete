#ifndef MANO_GAME_NET_SERVER_BOTS_CALL_H
#define MANO_GAME_NET_SERVER_BOTS_CALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"

/// Starts one model call for `bot` on a worker, writing into its shared
/// completion slot; returns false when a call is already running or the
/// provider is unavailable.
bool mano_bot_start_call(mano_server_bots_t *controller,
                         mano_server_bot_t *bot);

/// Polls all in-flight bot calls and applies the component results once done.
void mano_bot_poll_calls(mano_server_bots_t *controller);

/// Sends the bot's next message to the room and schedules its next call.
void mano_bot_apply_reply(mano_server_bots_t *controller,
                          mano_server_bot_t *bot,
                          const mano_bot_action_t *action);

#endif // MANO_GAME_NET_SERVER_BOTS_CALL_H
