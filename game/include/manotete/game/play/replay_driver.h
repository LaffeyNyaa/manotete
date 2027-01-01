#ifndef MANO_GAME_PLAY_REPLAY_DRIVER_H
#define MANO_GAME_PLAY_REPLAY_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/play/driver.h"

typedef struct mano_playback mano_playback_t;

/// A driver for recording playback: the screen acts as an observer, there is
/// no room to administer, and moving the camera, teleporting, replaying a
/// history utterance and resolving an item image all forward to the playback.
typedef struct mano_play_replay_driver {
    mano_play_driver_t base;
} mano_play_replay_driver_t;

/// Installs the replay vtable in `driver` and clears its room probe. `driver`
/// may live on the stack or be embedded in playback state; `playback` must
/// outlive the driver.
void mano_play_replay_driver_init(mano_play_replay_driver_t *driver,
                                  const mano_playback_t *playback);

/// @return The plain driver view, borrowed for the lifetime of `driver`.
mano_play_driver_t *
mano_play_replay_driver_driver(mano_play_replay_driver_t *driver);

#endif // MANO_GAME_PLAY_REPLAY_DRIVER_H
