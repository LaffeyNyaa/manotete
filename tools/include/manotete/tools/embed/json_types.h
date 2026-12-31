#ifndef MANO_TOOLS_EMBED_JSON_TYPES_H
#define MANO_TOOLS_EMBED_JSON_TYPES_H

#include <stddef.h>

/// One key/value pair of a parsed JSON object. The pointers borrow from the
/// parse buffer owned by the enclosing mano_embed_json_document_t; `value`
/// is not NUL-terminated, its length is `value_size`.
typedef struct mano_embed_json_entry {
    const char *key;
    const char *value;
    size_t value_size;
} mano_embed_json_entry_t;

/// A parsed flat JSON object: every value must be a string. `entries` and
/// every string it borrows live in `buffer`, released once with free().
typedef struct mano_embed_json_document {
    mano_embed_json_entry_t *entries;
    size_t count;
    char *buffer;
} mano_embed_json_document_t;

typedef enum mano_embed_json_status {
    MANO_EMBED_JSON_OK = 0,
    MANO_EMBED_JSON_ALLOC,
    MANO_EMBED_JSON_IO,
    MANO_EMBED_JSON_PARSE,
    MANO_EMBED_JSON_SHAPE,
    MANO_EMBED_JSON_DUPLICATE
} mano_embed_json_status_t;

#endif // MANO_TOOLS_EMBED_JSON_TYPES_H
