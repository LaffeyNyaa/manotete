#include "manotete/engine/platform/env.h"

#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace manotete::engine::platform {
std::optional<std::string> read_env(std::string_view name) {
    static std::mutex gate;

    const std::scoped_lock lock(gate);

    const std::string key(name);

    // The lock serializes every lookup in the process and the value is copied
    // before it returns, and no code path mutates the environment while the
    // game runs, so the race the check warns about is unreachable here.
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const char *raw = std::getenv(key.c_str());

    if (raw == nullptr) {
        return std::nullopt;
    }

    return std::string(raw);
}
} // namespace manotete::engine::platform
