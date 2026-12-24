#ifndef MANOTETE_ENGINE_PLATFORM_MEMORY_H
#define MANOTETE_ENGINE_PLATFORM_MEMORY_H

#include <cstddef>
#include <optional>

namespace manotete::engine::platform {
/// @return Resident bytes, or nullopt when the platform cannot report it.
std::optional<std::size_t> resident_bytes();

std::optional<std::size_t> peak_resident_bytes();
} // namespace manotete::engine::platform

#endif // MANOTETE_ENGINE_PLATFORM_MEMORY_H
