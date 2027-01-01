#ifndef MANO_GAME_NET_LIBRARY_CHARACTER_H
#define MANO_GAME_NET_LIBRARY_CHARACTER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/model_types.h"

/// Finds the host library's character with `id`.
/// @param game Borrowed game instance; its library index is consulted.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @return OK and fills `*out` with a borrowed character when found.
mano_status_t mano_library_character(const void *game, const char *id,
                                     size_t id_size,
                                     const mano_character_t **out);

/// @return The local file backing `character_data`'s first sprite, caller
/// frees; an empty allocated string when none exists.
mano_text_result_t
mano_character_preview(const void *game,
                       const mano_character_t *character_data);

#endif // MANO_GAME_NET_LIBRARY_CHARACTER_H
