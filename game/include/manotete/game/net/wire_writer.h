#ifndef MANO_GAME_NET_WIRE_WRITER_H
#define MANO_GAME_NET_WIRE_WRITER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_core_types.h"

/// Writes UTF-8 text and fixed packet headers into a borrowed field or buffer.
/// The handle is opaque and borrows its destination; the caller owns the bytes
/// and keeps them alive for the writer's lifetime.
typedef struct mano_wire_writer mano_wire_writer_t;

/// Creates a writer over a borrowed NUL-terminated text field.
/// @param field Destination bytes; must not be NULL when `capacity` is
/// non-zero.
/// @param capacity Byte count of `field`, including its terminating NUL.
/// @return The new handle, or NULL on allocation failure.
mano_wire_writer_t *mano_wire_writer_create(char *field, size_t capacity);

/// Creates a writer over a borrowed byte buffer.
/// @param buffer Destination bytes; must not be NULL when `capacity` is
/// non-zero.
/// @param capacity Byte count of `buffer`.
/// @return The new handle, or NULL on allocation failure.
mano_wire_writer_t *mano_wire_writer_create_bytes(uint8_t *buffer,
                                                  size_t capacity);

/// Releases `writer`; NULL is a no-op.
void mano_wire_writer_destroy(mano_wire_writer_t *writer);

/// Writes `text` into the destination as a NUL-terminated UTF-8 string,
/// truncating at a whole code point so a trailing lead byte never survives.
/// @param writer Writer to use; must not be NULL.
/// @param text Borrowed text; may be NULL when `size` is zero.
/// @param size Byte count of `text`.
void mano_wire_writer_copy(mano_wire_writer_t *writer, const char *text,
                           size_t size);

/// Writes one `mano_message_resource_part_t` header for `part` and returns the
/// payload slice of the file it describes.
/// @param writer Writer whose destination starts with the header; not NULL.
/// @param hash Content digest of `MANO_HASH_SIZE` bytes; not NULL.
/// @param part Chunk ordinal and total size; not NULL.
/// @param out Receives the offset and byte count of the payload.
void mano_wire_writer_frame_part(mano_wire_writer_t *writer,
                                 const uint8_t *hash,
                                 const mano_resource_chunk_header_t *part,
                                 mano_resource_part_span_t *out);

/// Copies up to `MANO_HASH_SIZE` bytes of `hash` into `out`, zeroing any tail.
/// @param hash Borrowed digest bytes; not NULL.
/// @param size Byte count of `hash`.
/// @param out Destination of `MANO_HASH_SIZE` bytes; not NULL.
void mano_wire_writer_store_hash(const uint8_t *hash, size_t size,
                                 uint8_t *out);

#endif // MANO_GAME_NET_WIRE_WRITER_H
