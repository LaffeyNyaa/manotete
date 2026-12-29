#ifndef MANO_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
#define MANO_ENGINE_PLATFORM_ARCHIVE_FORMAT_H

#include <stddef.h>
#include <stdint.h>

// A real package stays far below the 2 GiB the recording library keeps across
// all recordings, so a legitimate export never approaches this bound.
#define MANO_ARCHIVE_MAX_UNCOMPRESSED_BYTES (2ULL * 1024ULL * 1024ULL * 1024ULL)

// Even a marathon session writes one voice file per utterance plus one file per
// used asset, so this half of the ZIP format's 65535-entry ceiling stays far
// above any real package while it still bounds a crafted central directory.
#define MANO_ARCHIVE_MAX_ENTRIES 32768U

// Plain ZIP records every size and local-header offset in a 32-bit field, and
// that field's all-ones value marks the ZIP64 extended field, which stays
// unsupported in both directions: an entry at or above this bound is refused
// instead of written or read through an extended field.
#define MANO_ARCHIVE_MAX_ZIP32 0xFFFFFFFFULL

// The entry count a plain central directory can express; the writer refuses
// more entries rather than switching the archive to ZIP64.
#define MANO_ARCHIVE_MAX_WRITTEN_ENTRIES 0xFFFFU

// One entry name has to fit the 16-bit name-length field of both headers.
#define MANO_ARCHIVE_MAX_NAME_BYTES 0xFFFFU

#define MANO_ARCHIVE_FLAG_ENCRYPTED 0x0001U
// General-purpose bit 11: entry names are UTF-8. The writer sets it when a
// name holds a non-ASCII byte, so external tools read the names correctly.
#define MANO_ARCHIVE_FLAG_UTF8 0x0800U
#define MANO_ARCHIVE_METHOD_STORED 0U
#define MANO_ARCHIVE_METHOD_DEFLATED 8U

#define MANO_ARCHIVE_LOCAL_HEADER_SIGNATURE 0x04034B50U
#define MANO_ARCHIVE_LOCAL_HEADER_LENGTH 30U
#define MANO_ARCHIVE_CENTRAL_HEADER_SIGNATURE 0x02014B50U
#define MANO_ARCHIVE_CENTRAL_HEADER_LENGTH 46U
#define MANO_ARCHIVE_END_SIGNATURE 0x06054B50U
#define MANO_ARCHIVE_END_LENGTH 22U

// The end record trails an optional comment that may fill at most one 16-bit
// length field, so this window is the furthest back its signature can start.
#define MANO_ARCHIVE_END_SEARCH_BYTES (MANO_ARCHIVE_END_LENGTH + 0xFFFFU)

// Both headers carry 20 as the minimum version needed for the deflate method.
#define MANO_ARCHIVE_VERSION 20U

#endif // MANO_ENGINE_PLATFORM_ARCHIVE_FORMAT_H
