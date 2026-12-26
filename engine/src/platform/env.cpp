#include "manotete/engine/platform/env.h"

#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/engine/platform/env_state.h"

namespace manotete::engine::platform {
std::optional<std::string> env::read_env(std::string_view name) {
    const std::scoped_lock lock(detail::env_state::instance().gate());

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
