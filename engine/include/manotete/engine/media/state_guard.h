#ifndef MANO_ENGINE_MEDIA_STATE_GUARD_H
#define MANO_ENGINE_MEDIA_STATE_GUARD_H

#include <SDL3/SDL.h>

/// Holds one audio lock for the lifetime of the value. A null mutex skips
/// locking because the device never opened and no callback can race.
typedef struct mano_state_guard {
    SDL_Mutex *lock;
} mano_state_guard_t;

/// Takes `mutex` when it is not NULL.
mano_state_guard_t mano_state_guard_enter(SDL_Mutex *mutex);

/// Releases the lock taken by `enter`.
void mano_state_guard_leave(mano_state_guard_t *guard);

#endif // MANO_ENGINE_MEDIA_STATE_GUARD_H
