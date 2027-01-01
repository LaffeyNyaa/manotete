#ifndef MANO_GAME_NET_SERVER_STANDING_H
#define MANO_GAME_NET_SERVER_STANDING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/play/room_types.h"

/// @return The anchor a presence with `id` in `scene` belongs to, or 0.
uint32_t mano_standing_anchor(const mano_message_player_t *presence);

/// @return OK when `presence` takes part in standing groups.
mano_status_t mano_standing_counts(const mano_message_player_t *presence);

/// @return The size of the group anchored at `anchor` in `scene`.
size_t mano_standing_group_size(const mano_play_player_t *room,
                                size_t room_count, uint32_t anchor,
                                int32_t scene);

#endif // MANO_GAME_NET_SERVER_STANDING_H
