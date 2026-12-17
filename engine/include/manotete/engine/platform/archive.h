#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/core/bytes.h"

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

/** Inflates one whole raw DEFLATE stream — the header-less form the build-time
    embed scripts compress the About and locale blobs with. Fails unless the
    stream ends cleanly after exactly `expected_size` bytes, so a corrupt blob
    can never hand the caller a short table. */
bool raw_inflate(core::const_byte_span source, std::size_t expected_size,
                 std::vector<std::uint8_t> &out);

/** Compresses `source` into a single whole raw DEFLATE stream, the counterpart
    of `raw_inflate` for producers that cannot run the build-time scripts. */
bool raw_deflate(core::const_byte_span source, std::vector<std::uint8_t> &out);
} // namespace manotete::engine::platform::archive

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_H
