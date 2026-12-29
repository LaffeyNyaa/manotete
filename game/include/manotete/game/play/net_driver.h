#ifndef MANO_GAME_PLAY_NET_DRIVER_H
#define MANO_GAME_PLAY_NET_DRIVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"

typedef struct mano_session mano_session_t;

/// Presents a live session to the play screen as its driver. The screen never
/// builds a network message itself: the admin packets it asks for go through
/// this adapter, which knows the session behind them.
typedef struct mano_play_net_driver mano_play_net_driver_t;

/// Creates the driver for `session`; the session must outlive the driver.
/// @return The new handle, or NULL when it cannot be allocated.
mano_play_net_driver_t *mano_play_net_driver_create(mano_session_t *session);

/// Releases the driver; NULL is a no-op.
void mano_play_net_driver_destroy(mano_play_net_driver_t *driver);

/// @return The session this driver speaks for, so its owner can rebuild the
/// adapter when the room is replaced.
mano_session_t *
mano_play_net_driver_session(const mano_play_net_driver_t *driver);

/// @return The plain driver view, borrowed for the lifetime of `driver`.
mano_play_driver_t *mano_play_net_driver_driver(mano_play_net_driver_t *driver);

/// @return The room-capability view, borrowed for the lifetime of `driver`.
mano_play_room_driver_t *
mano_play_net_driver_room_driver(mano_play_net_driver_t *driver);

#endif // MANO_GAME_PLAY_NET_DRIVER_H
