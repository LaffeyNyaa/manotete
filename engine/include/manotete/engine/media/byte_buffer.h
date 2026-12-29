#ifndef MANO_ENGINE_MEDIA_BYTE_BUFFER_H
#define MANO_ENGINE_MEDIA_BYTE_BUFFER_H

#include <stddef.h>
#include <stdint.h>

/// A growable byte sink filled by an encoder that emits its output across
/// several calls. `data` holds `size` valid bytes within a block of
/// `capacity` bytes; the encoder grows the block as pages arrive, and the
/// caller that declared the sink releases the block with `free(buffer.data)`.
/// Zero-initialize it before the first fill, so it starts empty.
typedef struct mano_byte_buffer {
    uint8_t *data;
    size_t size;
    size_t capacity;
} mano_byte_buffer_t;

#endif // MANO_ENGINE_MEDIA_BYTE_BUFFER_H
