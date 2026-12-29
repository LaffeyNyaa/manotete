#ifndef MANO_ENGINE_CORE_JSON_TYPES_H
#define MANO_ENGINE_CORE_JSON_TYPES_H

#include <stdbool.h>
#include <stddef.h>

/// The value kind one JSON node holds. A number is always stored as a double,
/// so a caller never depends on how the document spelled it.
typedef enum mano_json_kind {
    MANO_JSON_NULL = 0,
    MANO_JSON_BOOL,
    MANO_JSON_NUMBER,
    MANO_JSON_STRING,
    MANO_JSON_ARRAY,
    MANO_JSON_OBJECT,
} mano_json_kind_t;

/// One node of a JSON document, shaped as a C linked list: an array is a chain
/// of children, and an object a chain of children that each carry a copied
/// `key`. A node owns its key, its text, its children and its members. Callers
/// read the fields directly and build or release trees through the
/// `mano_json_*` functions.
typedef struct mano_json {
    mano_json_kind_t kind;

    /// Member name, owned by the node; NULL for an array element or a root.
    char *key;

    /// Number of bytes in `key`, excluding the terminator.
    size_t key_size;

    /// String contents plus a terminator, owned by the node; NULL unless the
    /// node is a string.
    char *text;

    /// Number of bytes in `text`, excluding the terminator.
    size_t text_size;

    /// First child of an array or object, owned by the node.
    struct mano_json *child;

    /// Next sibling, owned by the parent node.
    struct mano_json *next;

    union {
        bool boolean;
        double number;
    } value;
} mano_json_t;

#endif // MANO_ENGINE_CORE_JSON_TYPES_H
