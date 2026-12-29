#ifndef MANO_GAME_PLAY_MUSIC_TYPES_H
#define MANO_GAME_PLAY_MUSIC_TYPES_H

#include <stdint.h>

#include "manotete/game/net/protocol_core.h"

/// The authoritative index after one update, and whether it was advanced here
/// so the host can publish the change.
typedef struct mano_play_music_update_result {
    uint32_t index;
    bool advanced;
} mano_play_music_update_result_t;

#endif // MANO_GAME_PLAY_MUSIC_TYPES_H
