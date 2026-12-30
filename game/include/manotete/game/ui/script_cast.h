#ifndef MANO_GAME_UI_SCRIPT_CAST_H
#define MANO_GAME_UI_SCRIPT_CAST_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/ui/script_cast_types.h"

/// Releases every owned id and name in `list` and zeroes it.
/// @param list List to clear; NULL is a no-op.
void mano_script_character_choice_list_destroy(
    mano_script_character_choice_list_t *list);

/// Appends a choice owning copies of `id` and `name`.
/// @param list List to extend.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @param name Borrowed display name.
/// @param name_size Byte count of `name`.
/// @return OK, ERR_INVALID for a NULL text with a non-zero size, or ERR_ALLOC.
mano_status_t mano_script_character_choice_list_push(
    mano_script_character_choice_list_t *list, const char *id, size_t id_size,
    const char *name, size_t name_size);

#endif // MANO_GAME_UI_SCRIPT_CAST_H
