#ifndef MANO_GAME_NET_BOT_REPLY_TRANSCRIPT_H
#define MANO_GAME_NET_BOT_REPLY_TRANSCRIPT_H

#include <stddef.h>

#include "manotete/engine/online/chat_types.h"
#include "manotete/game/net/bot_brain_types.h"
#include "manotete/game/net/server_bots_types.h"

/// Records the reported token usage of a finished call on `bot`.
void mano_bot_record_usage(mano_server_bot_t *bot,
                           const mano_chat_usage_t *usage);

/// Releases the payload strings of a finished call result.
void mano_bot_release_call_result(mano_bot_call_result_t *result);

/// Folds pending entries and opens the assistant turn for `reply_text`; returns
/// its index in the provider transcript.
size_t mano_bot_open_reply(mano_server_bot_t *bot,
                           const mano_bot_call_result_t *result,
                           const char *reply_text, size_t reply_size);

/// Drops a reply the room refused to speak.
void mano_bot_drop_refused_reply(mano_server_bot_t *bot,
                                 size_t assistant_index);

/// Counts a compression failure; two in a row rebuild the transcript from the
/// system prompt and clear the context watermark.
void mano_bot_note_compression_failure(mano_server_bot_t *bot,
                                       const char *system_prompt,
                                       size_t system_size);

#endif // MANO_GAME_NET_BOT_REPLY_TRANSCRIPT_H
