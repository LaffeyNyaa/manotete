#ifndef MANO_GAME_PLAY_REPLAY_DRIVER_H
#define MANO_GAME_PLAY_REPLAY_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver.h"

/// A driver for recording playback: there is no room to administer, so the
/// room-only capabilities are absent and the actions are explicit no-ops.
/// Recording playback installs its own vtable to move its camera or replay a
/// history utterance.
typedef struct mano_play_replay_driver {
    mano_play_driver_t base;
} mano_play_replay_driver_t;

/// Installs the replay driver's no-op vtable in `driver` and clears its room
/// probe. `driver` may live on the stack or be embedded in playback state.
void mano_play_replay_driver_init(mano_play_replay_driver_t *driver);

/// @return The plain driver view, borrowed for the lifetime of `driver`.
mano_play_driver_t *
mano_play_replay_driver_driver(mano_play_replay_driver_t *driver);

#endif // MANO_GAME_PLAY_REPLAY_DRIVER_H
