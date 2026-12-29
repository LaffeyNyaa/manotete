#ifndef MANO_ENGINE_PLATFORM_ZIP_READER_H
#define MANO_ENGINE_PLATFORM_ZIP_READER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

/// Bounded random-access reader over one ZIP stream, guarding every offset
/// against the stream size. The stream is borrowed: opening and closing it
/// stays with the caller.
typedef struct mano_zip_reader mano_zip_reader_t;

/// Creates a reader over `stream`.
/// @param stream An open, seekable binary stream that must outlive the reader.
/// @return The new handle, or NULL when it cannot be allocated.
mano_zip_reader_t *mano_zip_reader_create(SDL_IOStream *stream);

/// Releases `reader`; NULL is a no-op. The borrowed stream stays open.
void mano_zip_reader_destroy(mano_zip_reader_t *reader);

/// @return True when the stream reports its size, so every later call is
/// meaningful.
bool mano_zip_reader_valid(const mano_zip_reader_t *reader);

/// @return The stream length in bytes, or zero for an invalid reader.
uint64_t mano_zip_reader_size(const mano_zip_reader_t *reader);

/// Moves the cursor to `position`.
/// @return True when `position` lies inside the stream and the seek succeeds.
bool mano_zip_reader_seek(mano_zip_reader_t *reader, uint64_t position);

/// Reads exactly `size` bytes at the cursor and advances it.
/// @param data Receives `size` bytes; may be NULL only when `size` is zero.
/// @return True when that many bytes lie before the end and the read succeeds.
bool mano_zip_reader_read(mano_zip_reader_t *reader, void *data, size_t size);

#endif // MANO_ENGINE_PLATFORM_ZIP_READER_H
