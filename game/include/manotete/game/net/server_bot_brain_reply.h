#ifndef MANO_GAME_NET_SERVER_BOT_BRAIN_REPLY_H
#define MANO_GAME_NET_SERVER_BOT_BRAIN_REPLY_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"

/// @return malloc'ed display name of `bot`, or NULL; caller frees.
char *mano_bot_display_name(const mano_server_bot_t *bot);

/// Resolves the speech a bot reply publishes.
mano_bot_reply_speech_t
mano_bot_reply_speech_resolve(const mano_server_bot_t *bot, const char *text,
                              size_t text_size, uint32_t utterance,
                              int32_t scene);

#endif // MANO_GAME_NET_SERVER_BOT_BRAIN_REPLY_H
