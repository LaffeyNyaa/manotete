#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_H

#include <cstdint>
#include <string>
#include <vector>

namespace manotete::engine::platform::archive {
/** One named byte payload stored in a package archive. */
struct entry {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

/** Reads all name and byte entries from a ZIP archive. */
bool read(const std::string &path, std::vector<entry> &entries);

/** Writes name and byte entries into a ZIP archive. */
bool write(const std::string &path, const std::vector<entry> &entries);

/** True when `value` is a relative path free of traversal and drive syntax. */
bool safe_relative(const std::string &value);
} // namespace manotete::engine::platform::archive

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
