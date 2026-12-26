#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_TYPES_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_TYPES_H

#include <cstdint>
#include <string>
#include <vector>

namespace manotete::engine::platform::archive {
/// One named byte payload stored in a package archive.
struct entry {
    std::string name;
    std::vector<std::uint8_t> bytes;
};
} // namespace manotete::engine::platform::archive

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_TYPES_H
