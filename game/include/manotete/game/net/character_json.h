#ifndef MANO_GAME_NET_CHARACTER_JSON_H
#define MANO_GAME_NET_CHARACTER_JSON_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/net/character_json_types.h"

/// Parses one character.json into `out`; returns false only when the text is
/// not a JSON object, so one mistyped field never discards the rest.
/// @param text Borrowed UTF-8 document text.
/// @param size Byte count of `text`.
/// @param out Receives the parsed fields; call `mano_character_json_destroy`.
/// @return True when the text was a JSON object.
bool mano_parse_character_json(const char *text, size_t size,
                               mano_character_json_t *out);

#endif // MANO_GAME_NET_CHARACTER_JSON_H
