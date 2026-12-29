#ifndef MANO_GAME_PLAY_ROOM_PRESENCE_NOTICES_H
#define MANO_GAME_PLAY_ROOM_PRESENCE_NOTICES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/play/room_types.h"

/// The name a notice uses: a character when the member plays one, the player
/// itself before it picked one, so no notice ever appears without a name.
/// @return OK and the owned name, which the caller frees.
mano_text_result_t
mano_play_room_presence_notices_notice_name(const mano_message_player_t *info,
                                            bool character);

/// Compares one member against the previous state and pushes the notice it
/// earned, if any.
void mano_play_room_presence_notices_update_member_notice(
    mano_play_room_t *room, const mano_play_player_t *speaker,
    const mano_play_player_t *previous, size_t previous_count,
    bool has_local_scene, int32_t local_scene);

#endif // MANO_GAME_PLAY_ROOM_PRESENCE_NOTICES_H
