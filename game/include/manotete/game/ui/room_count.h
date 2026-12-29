#ifndef MANO_GAME_UI_ROOM_COUNT_H
#define MANO_GAME_UI_ROOM_COUNT_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"

/// Formats the `present/limit` readout the room screens show. The caller frees
/// the returned text.
mano_text_result_t mano_format_room_count(unsigned present, unsigned limit);

#endif // MANO_GAME_UI_ROOM_COUNT_H
