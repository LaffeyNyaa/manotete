#include "manotete/engine/media/state_guard.h"

#include <SDL3/SDL.h>

mano_state_guard_t mano_state_guard_enter(SDL_Mutex *mutex) {
    mano_state_guard_t guard = {mutex};

    if (mutex != NULL) {
        SDL_LockMutex(mutex);
    }

    return guard;
}

void mano_state_guard_leave(mano_state_guard_t *guard) {
    if (guard == NULL) {
        return;
    }

    if (guard->lock != NULL) {
        SDL_UnlockMutex(guard->lock);
        guard->lock = NULL;
    }
}
