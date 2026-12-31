#ifndef MANO_TOOLS_EMBED_EMBED_TYPES_H
#define MANO_TOOLS_EMBED_EMBED_TYPES_H

typedef enum mano_embed_status {
    MANO_EMBED_OK = 0,
    MANO_EMBED_ALLOC,
    MANO_EMBED_IO,
    MANO_EMBED_CORRUPT
} mano_embed_status_t;

/// A file read result: borrowed-by-caller allocated bytes released with
/// free() by the caller.
typedef struct mano_embed_bytes_result {
    mano_embed_status_t status;
    uint8_t *data;
    size_t size;
} mano_embed_bytes_result_t;

#endif // MANO_TOOLS_EMBED_EMBED_TYPES_H
