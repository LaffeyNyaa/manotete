#ifndef MANO_GAME_NET_SERVER_BOTS_CONTEXT_H
#define MANO_GAME_NET_SERVER_BOTS_CONTEXT_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"

/// Appends one context entry to `bot` with the next ordinal.
void mano_bot_context_push(mano_server_bot_t *bot, uint8_t kind,
                           const char *speaker, size_t speaker_size,
                           const char *text, size_t text_size);

/// @return Number of bytes accounted for by `entry`.
size_t mano_bot_entry_bytes(const mano_bot_context_entry_t *entry);

/// Rebuilds the provider transcript from the bot's system prompt and folded
/// context so a compression rebuild starts from a clean prefix.
void mano_bot_rebuild_transcript(mano_server_bot_t *bot,
                                 const char *system_prompt, size_t system_size);

#endif // MANO_GAME_NET_SERVER_BOTS_CONTEXT_H
