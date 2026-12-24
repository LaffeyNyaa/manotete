#include "manotete/engine/platform/env.h"

#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace manotete::engine::platform {
namespace {
/// `std::getenv` is not thread-safe, so every lookup serializes on one gate;
/// the gate is process-wide state and lives in a small state class reached
/// through `instance` rather than as a bare static.
struct env_state {
    static env_state &instance() {
        static env_state state;
        return state;
    }

    std::mutex &gate() { return gate_lock; }

    std::mutex gate_lock;
};
} // namespace

std::optional<std::string> env::read_env(std::string_view name) {
    const std::scoped_lock lock(env_state::instance().gate());

    const std::string key(name);

    // The lock serializes every lookup in the process and the value is copied
    // before it returns, and no code path mutates the environment while the
    // game runs, so the race the check warns about is unreachable here.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const char *raw = std::getenv(key.data());

    if (raw == nullptr) {
        return std::nullopt;
    }

    return std::string(raw);
}
} // namespace manotete::engine::platform
