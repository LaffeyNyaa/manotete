#ifndef MANOTETE_ENGINE_PLATFORM_ENV_H
#define MANOTETE_ENGINE_PLATFORM_ENV_H

#include <optional>
#include <string>
#include <string_view>

namespace manotete::engine::platform {
class env {
  public:
    /// Reads one environment variable without the process-wide race the raw
    /// `getenv` carries: the lookup is serialized and the value copied, so no
    /// caller ever holds a pointer into the environment block.
    /// @return Unset yields nullopt; a variable set to the empty string yields
    /// empty.
    /// @throws std::bad_alloc when a container or string grows.
    static std::optional<std::string> read_env(std::string_view name);
};
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_ENV_H
