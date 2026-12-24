#ifndef MANOTETE_ENGINE_MEDIA_STATE_GUARD_H
#define MANOTETE_ENGINE_MEDIA_STATE_GUARD_H

#include <SDL3/SDL.h>

namespace manotete::engine::media {
/// Holds the audio lock for one scope. The pointer member keeps the mix path
/// heap-free, and the destructor unlocks so a throwing queue append cannot
/// strand the device callback; a null mutex skips locking because the device
/// never opened and no callback can race.
class state_guard {
  public:
    explicit state_guard(SDL_Mutex *mutex);
    ~state_guard();

    state_guard(const state_guard &) = delete;
    state_guard &operator=(const state_guard &) = delete;
    state_guard(state_guard &&) = delete;
    state_guard &operator=(state_guard &&) = delete;

  private:
    SDL_Mutex *lock_;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_STATE_GUARD_H
