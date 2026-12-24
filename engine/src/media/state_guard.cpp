#include "manotete/engine/media/state_guard.h"

#include <SDL3/SDL.h>

namespace manotete::engine::media {
state_guard::state_guard(SDL_Mutex *mutex) : lock_(mutex) {
    if (lock_ != nullptr) {
        SDL_LockMutex(lock_);
    }
}

state_guard::~state_guard() {
    if (lock_ != nullptr) {
        SDL_UnlockMutex(lock_);
    }
}
} // namespace manotete::engine::media
