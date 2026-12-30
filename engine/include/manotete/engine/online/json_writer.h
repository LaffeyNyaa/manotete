#ifndef MANO_ENGINE_ONLINE_JSON_WRITER_H
#define MANO_ENGINE_ONLINE_JSON_WRITER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"

/// Sets member `key` of `object` to a new string node holding `value`.
/// @param object Object node to update.
/// @param key NUL-terminated member name.
/// @param value Borrowed string value; NULL is allowed only with a zero
/// `value_size`.
/// @return OK, ERR_INVALID for a NULL object or a NULL `value` with a non-zero
/// `value_size`, or ERR_ALLOC.
mano_status_t mano_json_writer_set_string(mano_json_t *object, const char *key,
                                          const char *value, size_t value_size);

/// Sets member `key` of `object` to a new boolean node holding `value`.
/// @param key NUL-terminated member name.
/// @return OK, ERR_INVALID for a NULL or non-object `object`, or ERR_ALLOC.
mano_status_t mano_json_writer_set_bool(mano_json_t *object, const char *key,
                                        bool value);

/// Sets member `key` of `object` to a new number node holding `value`.
/// @param key NUL-terminated member name.
/// @return OK, ERR_INVALID for a NULL or non-object `object`, or ERR_ALLOC.
mano_status_t mano_json_writer_set_number(mano_json_t *object, const char *key,
                                          double value);

/// Adds or replaces the member `key` of `object` with `child`, taking ownership
/// of `child` in every outcome; on failure `child` is released.
/// @param key NUL-terminated member name.
/// @return OK, ERR_INVALID for a NULL or non-object `object` or a NULL `child`,
/// or ERR_ALLOC.
mano_status_t mano_json_writer_set_child(mano_json_t *object, const char *key,
                                         mano_json_t *child);

/// Appends `child` as the last element of `array`, taking ownership of `child`
/// in every outcome; on failure `child` is released.
/// @return OK, ERR_INVALID for a NULL or non-array `array` or a NULL `child`,
/// or ERR_ALLOC.
mano_status_t mano_json_writer_push_child(mano_json_t *array,
                                          mano_json_t *child);

/// Appends a new string node holding `value` to `array`.
/// @param value Borrowed string value; NULL is allowed only with a zero
/// `value_size`.
/// @return OK, ERR_INVALID for a NULL or non-array `array` or a NULL `value`
/// with a non-zero `value_size`, or ERR_ALLOC.
mano_status_t mano_json_writer_push_string(mano_json_t *array,
                                           const char *value,
                                           size_t value_size);

#endif // MANO_ENGINE_ONLINE_JSON_WRITER_H
