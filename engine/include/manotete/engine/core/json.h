#ifndef MANO_ENGINE_CORE_JSON_H
#define MANO_ENGINE_CORE_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Creates a node holding null.
/// @return The node, or NULL when allocation fails.
mano_json_t *mano_json_create_null(void);

/// Creates a node holding `value`.
/// @return The node, or NULL when allocation fails.
mano_json_t *mano_json_create_bool(bool value);

/// Creates a node holding `value`.
/// @return The node, or NULL when allocation fails.
mano_json_t *mano_json_create_number(double value);

/// Creates a node holding a copy of `size` bytes at `text` plus a terminator.
/// @return The node, or NULL when allocation fails or `text` is NULL with a
/// non-zero `size`.
mano_json_t *mano_json_create_string(const char *text, size_t size);

/// Creates an empty array node.
/// @return The node, or NULL when allocation fails.
mano_json_t *mano_json_create_array(void);

/// Creates an empty object node.
/// @return The node, or NULL when allocation fails.
mano_json_t *mano_json_create_object(void);

/// Releases `value` and every node below it; NULL is a no-op.
void mano_json_destroy(mano_json_t *value);

/// Parses `size` bytes at `text` as one JSON document. Trailing bytes other
/// than whitespace are an error, as is invalid UTF-8, a malformed escape or a
/// number the double cannot hold.
/// @param out Receives the root node, owned by the caller; untouched on
/// failure.
/// @return OK, ERR_PARSE, ERR_ALLOC, or ERR_RANGE when nesting exceeds 256
/// levels.
mano_status_t mano_json_parse(const char *text, size_t size, mano_json_t **out);

/// Writes `value` as compact JSON: no whitespace, only the escapes JSON
/// requires, and each number in its shortest round-tripping form.
/// @return OK and the text, which the caller frees; ERR_INVALID for a
/// non-finite number or invalid UTF-8, ERR_RANGE when nesting exceeds 256
/// levels, or ERR_ALLOC.
mano_text_result_t mano_json_dump(const mano_json_t *value);

/// @return The child stored under `key`, or NULL when `object` is not an object
/// or holds no such key. The child is borrowed from `object`.
const mano_json_t *mano_json_get(const mano_json_t *object, const char *key,
                                 size_t key_size);

/// @return True when `object` is an object carrying `key`.
bool mano_json_has(const mano_json_t *object, const char *key, size_t key_size);

/// Adds or replaces the member `key` of `object` with `child`.
/// @param child Ownership passes to `object` on OK; on ERR_ALLOC or ERR_INVALID
/// the caller keeps and must release it. An existing member keeps its position.
/// `key` is copied.
/// @return OK, ERR_INVALID when `object` is not an object, `child` is NULL or
/// `child` is `object` itself, or ERR_ALLOC.
mano_status_t mano_json_set(mano_json_t *object, const char *key,
                            size_t key_size, mano_json_t *child);

/// Appends `child` as the last element of `array`.
/// @param child Ownership passes to `array` on OK; on ERR_ALLOC or ERR_INVALID
/// the caller keeps and must release it.
/// @return OK, ERR_INVALID when `array` is not an array or `child` is NULL, or
/// ERR_ALLOC.
mano_status_t mano_json_array_push(mano_json_t *array, mano_json_t *child);

/// Adds or replaces the member named by the NUL-terminated `key` with `child`.
/// @param child Ownership passes to `object` on success; on failure the node is
/// destroyed unless it is `object` itself.
/// @return OK, ERR_INVALID for an invalid argument, or ERR_ALLOC.
mano_status_t mano_json_set_owned(mano_json_t *object, const char *key,
                                  mano_json_t *child);

/// Adds or replaces the member named by the NUL-terminated `key` with a copy
/// of the NUL-terminated `text`; NULL `text` stores the empty string.
/// @return OK, ERR_INVALID for an invalid argument, or ERR_ALLOC.
mano_status_t mano_json_set_string(mano_json_t *object, const char *key,
                                   const char *text);

/// Adds or replaces the member named by the NUL-terminated `key` with
/// `value`.
/// @return OK, ERR_INVALID for an invalid argument, or ERR_ALLOC.
mano_status_t mano_json_set_number(mano_json_t *object, const char *key,
                                   double value);

/// Adds or replaces the member named by the NUL-terminated `key` with
/// `value`.
/// @return OK, ERR_INVALID for an invalid argument, or ERR_ALLOC.
mano_status_t mano_json_set_bool(mano_json_t *object, const char *key,
                                 bool value);

/// Appends `child` as the last element of `array`, destroying `child` when the
/// push fails.
/// @param child Ownership passes to `array` on success.
/// @return OK, ERR_INVALID for an invalid argument, or ERR_ALLOC.
mano_status_t mano_json_array_push_owned(mano_json_t *array,
                                         mano_json_t *child);

/// Reads the JSON number spelled by `size` bytes at `text`, independent of the
/// C locale's decimal separator.
/// @param out Receives the value; untouched on failure.
/// @return OK, ERR_INVALID when the text is empty or NULL, ERR_PARSE when it is
/// not one number or lies outside the double range, or ERR_ALLOC.
mano_status_t mano_json_number_parse(const char *text, size_t size,
                                     double *out);

/// Writes `value` in the shortest decimal form that reads back as the same
/// double, spelled for JSON and independent of the C locale.
/// @return OK and the text, which the caller frees; ERR_INVALID for a
/// non-finite value, or ERR_ALLOC.
mano_text_result_t mano_json_number_format(double value);

#endif // MANO_ENGINE_CORE_JSON_H
