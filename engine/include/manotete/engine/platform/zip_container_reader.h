#ifndef MANO_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H
#define MANO_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/archive_types.h"
#include "manotete/engine/platform/zip_reader.h"

/// Parses one central directory through a borrowed zip reader and extracts
/// entries from it on demand. One instance lives per reading call rather than
/// on the reader, because the recording library may unpack several packages on
/// different worker threads at once.
typedef struct mano_zip_container_reader mano_zip_container_reader_t;

/// Opens the central directory of the archive behind `source`.
/// @param source A valid reader that must outlive the returned handle.
/// @param out_reader Receives the new handle, untouched on failure.
/// @return OK, ERR_INVALID for a NULL argument or an invalid source,
/// ERR_UNSUPPORTED for a multi-disk, ZIP64 or encrypted archive, ERR_RANGE
/// when the declared entry count exceeds what a plain central directory can
/// express, ERR_PARSE when the end record or a directory record is malformed,
/// ERR_ALLOC, or ERR_IO when the stream rejects a read.
mano_status_t
mano_zip_container_reader_open(mano_zip_reader_t *source,
                               mano_zip_container_reader_t **out_reader);

/// Releases `reader`; NULL is a no-op.
void mano_zip_container_reader_destroy(mano_zip_container_reader_t *reader);

/// @return The entry count the central directory declares, or zero for NULL.
uint32_t
mano_zip_container_reader_count(const mano_zip_container_reader_t *reader);

/// Fills `out` from the central directory record of entry `index`. Every
/// record the reader accepts is plain ZIP32, so no field here can hold the
/// all-ones ZIP64 marker.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_RANGE when `index` is
/// out of range.
mano_status_t
mano_zip_container_reader_stat(const mano_zip_container_reader_t *reader,
                               uint32_t index,
                               mano_zip_container_entry_record_t *out);

/// Reads the full stored name of entry `index` into an owned NUL-terminated
/// buffer; the byte-level copy is not truncated the way a fixed-size stat
/// field would be.
/// @param out_name Receives the owned buffer, untouched on failure; the caller
/// releases it with `free`.
/// @param out_size Receives the name length without its terminator.
/// @return OK, ERR_INVALID for a NULL argument, ERR_RANGE for an out-of-range
/// index, ERR_PARSE for an empty stored name, ERR_ALLOC, or ERR_IO when the
/// directory bytes cannot be read back.
mano_status_t
mano_zip_container_reader_name(const mano_zip_container_reader_t *reader,
                               uint32_t index, char **out_name,
                               size_t *out_size);

/// Confirms the local header at `record.local_header_offset` still leads to
/// the same entry the central directory described: same signature, method and
/// name, no encryption, and a payload that stays inside the stream.
/// @param record The central directory record the caller read through stat.
/// @param expected_name The name bytes the local header must repeat.
/// @param expected_size Byte count of `expected_name`.
/// @return True when every field agrees.
bool mano_zip_container_reader_local_header_matches(
    const mano_zip_container_reader_t *reader,
    const mano_zip_container_entry_record_t *record, const char *expected_name,
    size_t expected_size);

/// Extracts one whole entry, bounded against the size the request promised.
/// Stored entries are copied straight out; deflated entries are inflated with
/// the entry's CRC checked against the result.
/// @param request The entry index and the uncompressed size its central
/// directory record reported.
/// @param out Receives an owned buffer with the uncompressed bytes, or NULL
/// when the entry is empty; the caller releases it with `free`. Left untouched
/// on failure.
/// @param out_size Receives the decompressed length, which equals
/// `request.expected_size`.
/// @return OK, ERR_INVALID for a NULL argument or a request whose expected
/// size disagrees with the central directory, ERR_RANGE for an out-of-range
/// index, an entry at the 4 GiB marker or output past the promised size,
/// ERR_UNSUPPORTED for an encrypted entry or an unsupported method, ERR_PARSE
/// for a malformed local header, a corrupt stream, trailing compressed bytes
/// or a CRC mismatch, ERR_ALLOC, or ERR_IO when the entry bytes cannot be
/// read.
mano_status_t
mano_zip_container_reader_extract(const mano_zip_container_reader_t *reader,
                                  mano_zip_container_extract_request_t request,
                                  uint8_t **out, size_t *out_size);

#endif // MANO_ENGINE_PLATFORM_ZIP_CONTAINER_READER_H
