#ifndef MANO_GAME_UI_CARDS_DIALOG_H
#define MANO_GAME_UI_CARDS_DIALOG_H

#include <stddef.h>

#include "manotete/game/core/game_types.h"

typedef struct mano_game mano_game_t;

/// Formats the localized delete confirmation naming the character, map,
/// expression or scene currently targeted by `game`'s delete state.
/// @param game Game holding the delete kind and index.
/// @param out Caller buffer receiving the NUL-terminated confirmation text.
/// @param capacity Byte capacity of `out`.
/// @return True when a delete kind and matching entity were found.
bool mano_cards_dialog_delete_confirm_text(const mano_game_t *game, char *out,
                                           size_t capacity);

/// Formats one localized delete confirmation template for `name`.
/// @param key Catalog key naming the printf template.
/// @param key_size Byte length of `key`.
/// @param name Entity display name to substitute.
/// @param out Caller buffer receiving the NUL-terminated text.
/// @param capacity Byte capacity of `out`.
/// @return True when the key exists and the text fit.
bool mano_cards_dialog_format_delete(const char *key, size_t key_size,
                                     const char *name, char *out,
                                     size_t capacity);

#endif // MANO_GAME_UI_CARDS_DIALOG_H
