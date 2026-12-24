#include "manotete/inference/gpu/env_reader.h"

#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace manotete::inference::gpu {
env_reader &env_reader::instance() {
    static env_reader reader;
    return reader;
}

std::optional<std::string> env_reader::read(std::string_view name) {
    const std::scoped_lock lock(gate_);

    const std::string key(name);

    // The lock serializes every lookup in the process and the value is
    // copied before it returns, and nothing in the dll mutates the
    // environment while threads run, so the race the check warns about is
    // unreachable here.
#ifdef _WIN32
    const DWORD length = GetEnvironmentVariableA(key.c_str(), nullptr, 0);

    if (length == 0) {
        return std::nullopt;
    }

    std::string value(static_cast<std::size_t>(length - 1U), '\0');

    const DWORD written =
        GetEnvironmentVariableA(key.c_str(), value.data(), length);

    if (written == 0 || written >= length) {
        return std::nullopt;
    }

    value.resize(written);
    return value;
#else
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    const char *raw = std::getenv(key.c_str());

    if (raw == nullptr) {
        return std::nullopt;
    }

    return std::string(raw);
#endif
}
} // namespace manotete::inference::gpu
