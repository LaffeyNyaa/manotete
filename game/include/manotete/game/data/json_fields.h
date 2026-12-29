#ifndef MANO_GAME_DATA_JSON_FIELDS_H
#define MANO_GAME_DATA_JSON_FIELDS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"

/// Stateless readers that interpret JSON values under the package format's type
/// and saturation rules, so every reader shares one contract. A stored integer
/// is recognised as a finite whole number inside the 64-bit integer range,
/// because the engine carries every JSON number as a double.
///
/// The engine's JSON layer holds every number as a double, so a spelling such
/// as `3.0` cannot be told apart from `3`; both read as integers here.

/// Reads a stored integer: a finite whole number, saturated into the int64
/// range. The engine's JSON layer keeps every number as a double, so `3.0` and
/// `3` both read as integers here.
/// @param value JSON value to read; may be NULL.
/// @param out Receives the integer on success; may be NULL when only the test
/// matters.
/// @return True when `value` is a whole number.
bool mano_json_fields_whole(const mano_json_t *value, int64_t *out);

/// A JSON integer saturated to the int range: a value past either end lands on
/// the nearer bound.
/// @param value JSON value to read; a non-integer (or NULL) reads as zero.
/// @return The saturated integer.
int mano_json_fields_clamped_int(const mano_json_t *value);

/// A JSON integer saturated to one byte, with a negative one reading zero.
/// @param value JSON value to read; a non-integer (or NULL) reads as zero.
/// @return The saturated byte.
uint8_t mano_json_fields_clamped_byte(const mano_json_t *value);

/// Optional-strict reader: a missing key leaves `out` untouched and succeeds; a
/// key of the wrong type fails.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Borrowed address of the owned destination; replaced only when the
/// key exists as a string. An empty string stores NULL.
/// @return True if the key is absent or is a string.
bool mano_json_fields_read_string(const mano_json_t *object, const char *key,
                                  size_t key_size, char **out);

/// Optional-strict integer reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Destination, written only when the key exists with a right type.
/// @return True if the key is absent or is an integer.
bool mano_json_fields_read_integer(const mano_json_t *object, const char *key,
                                   size_t key_size, int64_t *out);

/// Optional-strict saturated int reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Destination, written only when the key exists with a right type.
/// @return True if the key is absent or is an integer.
bool mano_json_fields_read_int(const mano_json_t *object, const char *key,
                               size_t key_size, int *out);

/// Reads an integer field written as any JSON number, accepting the
/// integer-valued floating numbers legacy documents may carry.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Destination, written only when the key exists as a number.
/// @return True if the key is absent or is a number.
bool mano_json_fields_read_numeric_int(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       int *out);

/// Optional-strict float reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Destination, written only when the key exists as a number.
/// @return True if the key is absent or is a number.
bool mano_json_fields_read_number(const mano_json_t *object, const char *key,
                                  size_t key_size, float *out);

/// Optional-strict boolean reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Destination, written only when the key exists as a boolean.
/// @return True if the key is absent or is a boolean.
bool mano_json_fields_read_boolean(const mano_json_t *object, const char *key,
                                   size_t key_size, bool *out);

/// Reads a stored three-component vector; a missing key leaves `out` untouched
/// and succeeds, a short or non-numeric array fails.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Receives the three components only when the array is well formed.
/// @return True if the key is absent or carries three numbers.
bool mano_json_fields_read_float_array(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       float out[3]);

/// Appends the integer entries of a stored array; a missing key leaves `out`
/// untouched and succeeds, a non-array or a non-integer entry fails.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Scene index list to append to; its block is created on first
/// append.
/// @return True if the key is absent or carries only integers. On failure the
/// entries appended before it stay in the list.
bool mano_json_fields_read_int_array(const mano_json_t *object, const char *key,
                                     size_t key_size,
                                     mano_scene_index_list_t *out);

/// Required-field reader: a missing key is a format error.
/// @param object JSON object to inspect.
/// @param key Field name that must be present.
/// @param key_size Byte count of `key`.
/// @param out Borrowed address of the owned destination.
/// @return True if the key is present as a string.
bool mano_json_fields_required_string(const mano_json_t *object,
                                      const char *key, size_t key_size,
                                      char **out);

/// Required-field integer reader.
/// @param object JSON object to inspect.
/// @param key Field name that must be present.
/// @param key_size Byte count of `key`.
/// @param out Destination written on success.
/// @return True if the key is present as an integer.
bool mano_json_fields_required_integer(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       int64_t *out);

/// Required-field boolean reader.
/// @param object JSON object to inspect.
/// @param key Field name that must be present.
/// @param key_size Byte count of `key`.
/// @param out Destination written on success.
/// @return True if the key is present as a boolean.
bool mano_json_fields_required_boolean(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       bool *out);

/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @return True when `object` carries `key` as an integer.
bool mano_json_fields_has_integer(const mano_json_t *object, const char *key,
                                  size_t key_size);

/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @return True when `object` carries `key` as a string.
bool mano_json_fields_has_string(const mano_json_t *object, const char *key,
                                 size_t key_size);

/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @return True when `object` carries `key` as a boolean or an integer.
bool mano_json_fields_has_boolean(const mano_json_t *object, const char *key,
                                  size_t key_size);

/// @param value JSON value to read.
/// @return The unsigned magnitude, zero for a non-integer or a negative one.
uint64_t mano_json_fields_unsigned_value(const mano_json_t *value);

/// Fallback readers: a missing or mistyped key yields `fallback`.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted value, or `fallback`.
uint64_t mano_json_fields_unsigned_or(const mano_json_t *object,
                                      const char *key, size_t key_size,
                                      uint64_t fallback);

/// Fallback signed integer reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted value, or `fallback`.
int64_t mano_json_fields_integer_or(const mano_json_t *object, const char *key,
                                    size_t key_size, int64_t fallback);

/// Fallback unsigned 32-bit reader, saturated to its type.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted value, or `fallback`.
uint32_t mano_json_fields_uint32_or(const mano_json_t *object, const char *key,
                                    size_t key_size, uint32_t fallback);

/// Fallback signed 32-bit reader, saturated to its type.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted value, or `fallback`.
int32_t mano_json_fields_int32_or(const mano_json_t *object, const char *key,
                                  size_t key_size, int32_t fallback);

/// Fallback unsigned 16-bit reader, saturated to its type.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted value, or `fallback`.
uint16_t mano_json_fields_uint16_or(const mano_json_t *object, const char *key,
                                    size_t key_size, uint16_t fallback);

/// @param value JSON value to read.
/// @param fallback Value used when the value is not an integer.
/// @return The byte, saturated to 255, or `fallback`.
uint8_t mano_json_fields_byte_value(const mano_json_t *value, uint8_t fallback);

/// Fallback byte reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The byte, saturated to 255, or `fallback`.
uint8_t mano_json_fields_byte_or(const mano_json_t *object, const char *key,
                                 size_t key_size, uint8_t fallback);

/// Whether the value is a boolean, or a number that is not zero: a journal
/// wrote its flags as `0` and `1`, so both spellings mean the same here.
/// @param value JSON value to read.
/// @param fallback Value used when the value is neither boolean nor integer.
/// @return The interpreted boolean, or `fallback`.
bool mano_json_fields_boolean_value(const mano_json_t *value, bool fallback);

/// Fallback boolean reader.
/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param fallback Value used when the field is absent or mistyped.
/// @return The interpreted boolean, or `fallback`.
bool mano_json_fields_boolean_or(const mano_json_t *object, const char *key,
                                 size_t key_size, bool fallback);

/// @param object JSON object to inspect.
/// @param key Field name to look for.
/// @param key_size Byte count of `key`.
/// @param out Borrowed address of the owned result; cleared or set to a copy
/// of the field's text; NULL when absent or mistyped.
/// @return OK, ERR_INVALID for a NULL `out` or a NULL `key` with a non-zero
/// size, or ERR_ALLOC.
mano_status_t mano_json_fields_text_or(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       char **out);

#endif // MANO_GAME_DATA_JSON_FIELDS_H
