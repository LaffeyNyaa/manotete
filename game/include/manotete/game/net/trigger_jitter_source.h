#ifndef MANO_GAME_NET_TRIGGER_JITTER_SOURCE_H
#define MANO_GAME_NET_TRIGGER_JITTER_SOURCE_H

#include <stdint.h>

/// The shared 1-3 s delay window every bot trigger draws, derived from the
/// owning object and the current tick so no process-wide mutable state is
/// needed.
#define MANO_TRIGGER_JITTER_MIN_MS 1000ULL
#define MANO_TRIGGER_JITTER_MAX_MS 3000ULL

/// @param owner Address identifying the scheduling object, so independent
/// owners draw different delays at the same tick.
/// @return A delay in `[MANO_TRIGGER_JITTER_MIN_MS,
/// MANO_TRIGGER_JITTER_MAX_MS]`.
uint64_t mano_trigger_jitter_draw(const void *owner);

#endif // MANO_GAME_NET_TRIGGER_JITTER_SOURCE_H
