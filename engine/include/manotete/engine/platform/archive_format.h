#ifndef MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
#define MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H

#include <cstddef>
#include <cstdint>

#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/zip_reader.h"
#include "manotete/engine/platform/zip_writer.h"

namespace manotete::engine::platform::archive::detail {
/// A real package stays far below the 2 GiB that the recording library keeps
/// across all recordings, so a legitimate export never approaches this bound.
inline constexpr std::uint64_t max_uncompressed_bytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;

/// Even a marathon session writes one voice file per utterance plus one file
/// per used asset, so this half of the ZIP format's 65535-entry ceiling stays
/// far above any real package while it still bounds a crafted central
/// directory.
inline constexpr std::uint32_t max_entries = 32768;

/// Plain ZIP records every size and local-header offset in a 32-bit field, and
/// that field's all-ones value marks the ZIP64 extended field, which stays
/// unsupported in both directions: an entry at or above this bound is refused
/// instead of written or read through an extended field.
inline constexpr std::uint64_t max_zip32 = 0xFFFFFFFFULL;

/// The entry count a plain central directory can express; the writer refuses
/// more entries rather than switching the archive to ZIP64.
inline constexpr std::size_t max_written_entries = 0xFFFFU;

/// One entry name has to fit the 16-bit name-length field of both headers.
inline constexpr std::size_t max_name_bytes = 0xFFFFU;

inline constexpr std::uint16_t flag_encrypted = 0x0001;
inline constexpr std::uint16_t method_stored = 0;
inline constexpr std::uint16_t method_deflated = 8;

inline constexpr std::uint32_t local_header_signature = 0x04034b50;
inline constexpr std::size_t local_header_length = 30;
} // namespace manotete::engine::platform::archive::detail

#endif // MANOTETE_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
