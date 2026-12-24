#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::platform::archive {
/// One named byte payload stored in a package archive.
struct entry {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

/// Reads and writes ZIP packages and raw DEFLATE blobs.
class archive_io {
  public:
    static bool read(const std::string &path, std::vector<entry> &entries);

    static bool write(const std::string &path,
                      const std::vector<entry> &entries);

    /// @return True for a relative path free of traversal and drive syntax.
    static bool safe_relative(const std::string &value);

    /// Inflates one whole raw DEFLATE stream — the header-less form the
    /// build-time embed scripts compress the About and locale blobs with. Fails
    /// unless the stream ends cleanly after exactly `expected_size` bytes.
    /// @throws std::bad_alloc when a container or string grows.
    static bool raw_inflate(core::const_byte_span source,
                            std::size_t expected_size,
                            std::vector<std::uint8_t> &out);

    /// Compresses `source` into a single whole raw DEFLATE stream, the
    /// counterpart of `raw_inflate` for producers that cannot run the scripts.
    /// @throws std::bad_alloc when a container or string grows.
    static bool raw_deflate(core::const_byte_span source,
                            std::vector<std::uint8_t> &out);
};
} // namespace manotete::engine::platform::archive

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
