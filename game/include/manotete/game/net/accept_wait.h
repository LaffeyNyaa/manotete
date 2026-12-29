#ifndef MANO_GAME_NET_ACCEPT_WAIT_H
#define MANO_GAME_NET_ACCEPT_WAIT_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/voice_prep_types.h"

/// What the host knows about one client's own loading progress.
typedef struct mano_accept_progress {
    bool ready;
    uint32_t missing;
    bool uploads_complete;
} mano_accept_progress_t;

/// @return The reason a client's own progress holds it back, or NONE when it
/// may enter as soon as the room allows it.
mano_accept_wait_t
mano_accept_wait_progress_of(const mano_accept_progress_t *progress);

/// @return The admission wait caused by voice preparation.
mano_accept_wait_t mano_accept_wait_of_voice(mano_voice_gate_block_t voice);

#endif // MANO_GAME_NET_ACCEPT_WAIT_H
