#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/platform/archive.h"

namespace manotete::engine::platform::archive::detail {
/** Incremental read and deflate sizes; the archive is streamed, never loaded
    whole, so one chunk bounds the temporary buffers of both directions. */
inline constexpr unsigned chunk_size = 1u << 20u;

inline constexpr std::uint16_t flag_encrypted = 0x0001;
inline constexpr std::uint16_t method_stored = 0;
inline constexpr std::uint16_t method_deflated = 8;

inline constexpr std::uint32_t local_header_signature = 0x04034b50;
inline constexpr std::uint32_t central_header_signature = 0x02014b50;
inline constexpr std::uint32_t eocd_signature = 0x06054b50;

inline constexpr std::size_t eocd_length = 22;
inline constexpr std::size_t local_header_length = 30;
inline constexpr std::size_t central_header_length = 46;

/** Reads a supported ZIP archive and accumulates every entry in memory. */
bool read_zip(const std::string &path, std::vector<entry> &entries);

/** Writes the entries as a ZIP archive; ZIP64 is unsupported by this format. */
bool write_zip(const std::string &path, const std::vector<entry> &entries);
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
