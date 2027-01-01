#ifndef MANO_GAME_NET_BOT_CHARACTER_PARSER_H
#define MANO_GAME_NET_BOT_CHARACTER_PARSER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_bots_types.h"

/// Parses a published `character.json` into the data one bot needs before it
/// may enter the room: the playable character, its persona and its sprite rels.
/// @param parsed Receives the parsed data, replacing its contents on success.
/// @param text Borrowed UTF-8 document text.
/// @param size Byte count of `text`.
/// @return Whether `text` was a character document at all.
mano_status_t mano_bot_parse_character(mano_bot_character_data_t *parsed,
                                       const char *text, size_t size);

/// Releases the owned texts and lists of `parsed`.
void mano_bot_character_data_destroy(mano_bot_character_data_t *parsed);

#endif // MANO_GAME_NET_BOT_CHARACTER_PARSER_H
