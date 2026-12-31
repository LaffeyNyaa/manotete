#ifndef MANO_TOOLS_EMBED_DEFLATE_TYPES_H
#define MANO_TOOLS_EMBED_DEFLATE_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// A growable byte buffer the DEFLATE encoder and decoder append to. Owns
/// `data`; the caller releases it with free().
typedef struct mano_deflate_buffer {
    uint8_t *data;
    size_t size;
    size_t capacity;
} mano_deflate_buffer_t;

typedef enum mano_deflate_status {
    MANO_DEFLATE_OK = 0,
    MANO_DEFLATE_ALLOC,
    MANO_DEFLATE_INPUT,
    MANO_DEFLATE_CORRUPT
} mano_deflate_status_t;

#endif // MANO_TOOLS_EMBED_DEFLATE_TYPES_H
