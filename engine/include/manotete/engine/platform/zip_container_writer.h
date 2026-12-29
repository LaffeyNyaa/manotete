#ifndef MANO_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H
#define MANO_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/zip_writer.h"

/// Writes one archive sequentially through a borrowed zip writer while keeping
/// the plain ZIP format: crossing a 32-bit size or the entry-count field would
/// force ZIP64, so every such crossing is refused instead of recorded.
typedef struct mano_zip_container_writer mano_zip_container_writer_t;

/// Opens the archive on `writer`.
/// @param writer A valid writer that must outlive the returned handle.
/// @return The new handle, or NULL when `writer` is NULL or not writable, or
/// the archive state cannot be allocated.
mano_zip_container_writer_t *
mano_zip_container_writer_create(mano_zip_writer_t *writer);

/// Releases `writer`; NULL is a no-op and leaves any partial archive as it
/// stands for the caller to remove.
void mano_zip_container_writer_destroy(mano_zip_container_writer_t *writer);

/// Deflates one entry and appends it to the archive.
/// @param writer The archive to append to.
/// @param name The stored name bytes.
/// @param name_size Byte count of `name`.
/// @param data The uncompressed payload; may be NULL when `data_size` is zero.
/// @param data_size Byte count of `data`.
/// @return OK, ERR_INVALID for a NULL writer, an empty name, a name over
/// 65535 bytes or holding a NUL, or data that is NULL with a non-zero size,
/// ERR_STATE after finish, ERR_UNSUPPORTED when the entry would force ZIP64,
/// ERR_RANGE when the archive would reach 4 GiB, ERR_ALLOC, or ERR_IO when the
/// stream rejects the block.
mano_status_t mano_zip_container_writer_add(mano_zip_container_writer_t *writer,
                                            const char *name, size_t name_size,
                                            const uint8_t *data,
                                            size_t data_size);

/// Finalizes the central directory and writes the end record.
/// @return OK, ERR_INVALID for a NULL writer, ERR_STATE when already finished,
/// ERR_RANGE when the archive crosses the 4 GiB or entry-count bound, or
/// ERR_IO when the stream rejects the directory.
mano_status_t
mano_zip_container_writer_finish(mano_zip_container_writer_t *writer);

#endif // MANO_ENGINE_PLATFORM_ZIP_CONTAINER_WRITER_H
