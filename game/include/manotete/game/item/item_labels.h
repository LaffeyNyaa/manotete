#ifndef MANO_GAME_ITEM_ITEM_LABELS_H
#define MANO_GAME_ITEM_ITEM_LABELS_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/item/item_types.h"

/// Localized location label: the scene name/number, or the role/player format.
/// @param where Borrowed location; must not be NULL.
/// @param scene_name Borrowed scene display name; empty selects the scene
/// number.
/// @param scene_name_size Byte count of `scene_name`.
/// @return OK and the localized label, which the caller frees; ERR_INVALID for
/// a NULL `where` or a NULL `scene_name` with a non-zero size, or ERR_ALLOC.
mano_text_result_t mano_item_location_text(const mano_item_location_t *where,
                                           const char *scene_name,
                                           size_t scene_name_size);

/// Localized system line for one action event.
/// @param event Borrowed event; must not be NULL.
/// @return OK and the localized line, which the caller frees; ERR_INVALID for
/// a NULL `event`, or ERR_ALLOC.
mano_text_result_t mano_item_event_text(const mano_item_action_event_t *event);

#endif // MANO_GAME_ITEM_ITEM_LABELS_H
