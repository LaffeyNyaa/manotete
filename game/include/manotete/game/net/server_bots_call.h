#ifndef MANO_GAME_NET_SERVER_BOTS_CALL_H
#define MANO_GAME_NET_SERVER_BOTS_CALL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_bots.h"

/// Starts one model call for `bot` on a worker, writing into its shared
/// completion slot; returns false when a call is already running or the
/// provider is unavailable.
mano_status_t mano_bot_start_call(mano_server_bots_t *controller,
                                  mano_server_bot_t *bot);

/// Polls all in-flight bot calls and applies the component results once done.
void mano_bot_poll_calls(mano_server_bots_t *controller);

/// Sends the bot's next message to the room and schedules its next call.
void mano_bot_apply_reply(mano_server_bots_t *controller,
                          mano_server_bot_t *bot,
                          const mano_bot_action_t *action);

/// Collects one finished call, finishes its reply or compression and may start
/// the next call.
void mano_bot_collect_call(mano_server_bots_t *controller,
                           mano_server_bot_t *bot, uint64_t now);

/// Drops `bot`'s in-flight call result without applying it.
void mano_bot_discard_pending_call(mano_server_bot_t *bot);

/// Executes every item tool call in `action` against the room and fills its
/// tool results.
void mano_bot_apply_item_calls(mano_server_bots_t *controller,
                               mano_server_bot_t *bot,
                               mano_bot_action_t *action,
                               const mano_server_data_t *data);

/// Appends the round's tool call and result entries to `bot`'s context.
void mano_bot_append_tool_traffic(mano_server_bot_t *bot,
                                  const mano_chat_tool_call_t *calls,
                                  size_t call_count,
                                  const mano_bot_action_t *action);

/// Applies one normal reply: items, memo, speech, move, tone and expression.
void mano_bot_finish_normal(mano_server_bots_t *controller,
                            mano_server_bot_t *bot,
                            mano_bot_call_result_t *pending,
                            mano_bot_content_cleaning_t *cleaned,
                            mano_bot_action_t *action);

/// Applies one finished summarization call to `bot`'s transcript.
void mano_bot_finish_compression(mano_server_bots_t *controller,
                                 mano_server_bot_t *bot,
                                 mano_bot_call_result_t *pending);

#endif // MANO_GAME_NET_SERVER_BOTS_CALL_H
