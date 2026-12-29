#ifndef MANO_GAME_NET_BOT_CONTEXT_TRIM_H
#define MANO_GAME_NET_BOT_CONTEXT_TRIM_H

#include <stddef.h>

#include "manotete/game/net/server_bots_types.h"

/// @return Accounted bytes of `entry`: its own size plus both strings.
size_t mano_bot_context_entry_bytes(const mano_bot_context_entry_t *entry);

/// Drops the oldest folded entries until `bot`'s context fits its budget,
/// keeping every entry the transcript has not folded yet.
void mano_bot_context_trim(mano_server_bot_t *bot);

#endif // MANO_GAME_NET_BOT_CONTEXT_TRIM_H
