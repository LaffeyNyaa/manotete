#ifndef MANO_ENGINE_PLATFORM_ZIP_WRITER_H
#define MANO_ENGINE_PLATFORM_ZIP_WRITER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"

/// Sequential writer over one ZIP stream, tracking the byte offset each local
/// header and data block starts at. The stream is borrowed: opening, closing
/// and replacing the file stays with the caller.
typedef struct mano_zip_writer mano_zip_writer_t;

/// Creates a writer over `stream`.
/// @param stream An open binary stream that must outlive the writer and stays
/// the caller's to close.
/// @return The new handle, or NULL when it cannot be allocated.
mano_zip_writer_t *mano_zip_writer_create(SDL_IOStream *stream);

/// Releases `writer`; NULL is a no-op. The borrowed stream stays open.
void mano_zip_writer_destroy(mano_zip_writer_t *writer);

/// @return True while the borrowed stream accepts writes.
bool mano_zip_writer_valid(const mano_zip_writer_t *writer);

/// Appends `size` bytes and advances the tracked position.
/// @param data The bytes to append; may be NULL only when `size` is zero.
/// @return OK, ERR_INVALID for a NULL `data`, or ERR_IO when the write falls
/// short of `size`.
mano_status_t mano_zip_writer_write(mano_zip_writer_t *writer, const void *data,
                                    size_t size);

/// @return The number of bytes appended so far.
uint64_t mano_zip_writer_position(const mano_zip_writer_t *writer);

/// Flushes the borrowed stream without closing it.
/// @return OK, or ERR_IO when a buffered byte does not reach the file.
mano_status_t mano_zip_writer_finish(mano_zip_writer_t *writer);

#endif // MANO_ENGINE_PLATFORM_ZIP_WRITER_H
