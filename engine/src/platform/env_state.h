#ifndef MANOTETE_ENGINE_PLATFORM_ENV_STATE_H
#define MANOTETE_ENGINE_PLATFORM_ENV_STATE_H

#include <mutex>

namespace manotete::engine::platform::detail {
/// `std::getenv` is not thread-safe, so every lookup serializes on one gate;
/// the gate is process-wide state and lives here rather than as a bare static.
class env_state {
  public:
    static env_state &instance();

    /// The gate one environment lookup holds for the whole `std::getenv` call.
    std::mutex &gate();

  private:
    env_state() = default;

    std::mutex gate_lock_;
};
} // namespace manotete::engine::platform::detail

#endif // MANOTETE_ENGINE_PLATFORM_ENV_STATE_H
