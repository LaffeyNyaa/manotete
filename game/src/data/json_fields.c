#include "manotete/game/data/json_fields.h"

#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/text.h"

// A stored integer is a finite whole number; the engine's JSON layer keeps
// every number as a double, so `3.0` and `3` read alike. Values past the int64
// range saturate to its nearer bound.
bool mano_json_fields_whole(const mano_json_t *value, int64_t *out) {
    if (value == NULL || value->kind != MANO_JSON_NUMBER) {
        return false;
    }

    const double number = value->value.number;

    if (!isfinite(number) || trunc(number) != number) {
        return false;
    }

    int64_t whole = 0;

    if (number >= 9223372036854775808.0) {
        whole = INT64_MAX;
    } else if (number < -9223372036854775808.0) {
        whole = INT64_MIN;
    } else {
        whole = (int64_t)number;
    }

    if (out != NULL) {
        *out = whole;
    }

    return true;
}

// The signed magnitude of a stored integer; `fallback` for anything else.
static int64_t signed_value(const mano_json_t *value, int64_t fallback) {
    int64_t whole = 0;
    return mano_json_fields_whole(value, &whole) ? whole : fallback;
}

// Saturates an int64 into the int range.
static int clamp_to_int(int64_t value) {
    if (value < (int64_t)INT_MIN) {
        return INT_MIN;
    }

    return value > (int64_t)INT_MAX ? INT_MAX : (int)value;
}

int mano_json_fields_clamped_int(const mano_json_t *value) {
    return clamp_to_int(signed_value(value, 0));
}

uint8_t mano_json_fields_clamped_byte(const mano_json_t *value) {
    const int64_t whole = signed_value(value, 0);

    if (whole < 0) {
        return 0U;
    }

    return whole > 255 ? 255U : (uint8_t)whole;
}

// Returns the child stored under `key`, or NULL when `object` is not an object
// or lacks the key.
static const mano_json_t *member(const mano_json_t *object, const char *key,
                                 size_t key_size) {
    if (object == NULL || object->kind != MANO_JSON_OBJECT) {
        return NULL;
    }

    return mano_json_get(object, key, key_size);
}

// The child at `index` of an array node, or NULL past its end.
static const mano_json_t *array_child(const mano_json_t *array, size_t index) {
    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return NULL;
    }

    const mano_json_t *child = array->child;

    for (size_t position = 0U; child != NULL && position < index; ++position) {
        child = child->next;
    }

    return child;
}

// Number of elements of an array node; zero for anything else.
static size_t array_count(const mano_json_t *array) {
    if (array == NULL || array->kind != MANO_JSON_ARRAY) {
        return 0U;
    }

    size_t count = 0U;

    for (const mano_json_t *child = array->child; child != NULL;
         child = child->next) {
        ++count;
    }

    return count;
}

// Reads the number a node holds; false for any other kind.
static bool number_of(const mano_json_t *value, double *out) {
    if (value == NULL || value->kind != MANO_JSON_NUMBER) {
        return false;
    }

    *out = value->value.number;
    return true;
}

// Reads the boolean a node holds; false for any other kind.
static bool bool_of(const mano_json_t *value, bool *out) {
    if (value == NULL || value->kind != MANO_JSON_BOOL) {
        return false;
    }

    *out = value->value.boolean;
    return true;
}

bool mano_json_fields_read_string(const mano_json_t *object, const char *key,
                                  size_t key_size, char **out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    if (value->kind != MANO_JSON_STRING || out == NULL) {
        return false;
    }

    return mano_text_assign(out, value->text, value->text_size) == MANO_OK;
}

bool mano_json_fields_read_integer(const mano_json_t *object, const char *key,
                                   size_t key_size, int64_t *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    int64_t whole = 0;

    if (!mano_json_fields_whole(value, &whole) || out == NULL) {
        return false;
    }

    *out = whole;
    return true;
}

bool mano_json_fields_read_int(const mano_json_t *object, const char *key,
                               size_t key_size, int *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    int64_t whole = 0;

    if (!mano_json_fields_whole(value, &whole) || out == NULL) {
        return false;
    }

    *out = clamp_to_int(whole);
    return true;
}

bool mano_json_fields_read_numeric_int(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       int *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    int64_t whole = 0;

    if (mano_json_fields_whole(value, &whole)) {
        if (out != NULL) {
            *out = clamp_to_int(whole);
        }

        return true;
    }

    double number = 0.0;

    if (value->kind != MANO_JSON_NUMBER || !number_of(value, &number) ||
        out == NULL) {
        return false;
    }

    if (number >= (double)INT_MAX) {
        *out = INT_MAX;
    } else if (number <= (double)INT_MIN) {
        *out = INT_MIN;
    } else {
        *out = (int)number;
    }

    return true;
}

bool mano_json_fields_read_number(const mano_json_t *object, const char *key,
                                  size_t key_size, float *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    double number = 0.0;

    if (!number_of(value, &number) || out == NULL) {
        return false;
    }

    *out = (float)number;
    return true;
}

bool mano_json_fields_read_boolean(const mano_json_t *object, const char *key,
                                   size_t key_size, bool *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    bool boolean = false;

    if (!bool_of(value, &boolean) || out == NULL) {
        return false;
    }

    *out = boolean;
    return true;
}

bool mano_json_fields_read_float_array(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       float out[3]) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    if (value->kind != MANO_JSON_ARRAY || array_count(value) < 3U ||
        out == NULL) {
        return false;
    }

    float parsed[3] = {0.0F, 0.0F, 0.0F};

    for (size_t index = 0U; index < 3U; ++index) {
        double number = 0.0;

        if (!number_of(array_child(value, index), &number)) {
            return false;
        }

        parsed[index] = (float)number;
    }

    out[0] = parsed[0];
    out[1] = parsed[1];
    out[2] = parsed[2];
    return true;
}

bool mano_json_fields_read_int_array(const mano_json_t *object, const char *key,
                                     size_t key_size,
                                     mano_scene_index_list_t *out) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return true;
    }

    if (value->kind != MANO_JSON_ARRAY || out == NULL) {
        return false;
    }

    const size_t count = array_count(value);

    for (size_t index = 0U; index < count; ++index) {
        int64_t whole = 0;

        if (!mano_json_fields_whole(array_child(value, index), &whole)) {
            return false;
        }

        if (mano_list_reserve((void **)&out->items, &out->capacity,
                              out->count + 1U, sizeof(int)) != MANO_OK) {
            return false;
        }

        out->items[out->count] = clamp_to_int(whole);
        out->count += 1U;
    }

    return true;
}

bool mano_json_fields_required_string(const mano_json_t *object,
                                      const char *key, size_t key_size,
                                      char **out) {
    return member(object, key, key_size) != NULL &&
           mano_json_fields_read_string(object, key, key_size, out);
}

bool mano_json_fields_required_integer(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       int64_t *out) {
    return member(object, key, key_size) != NULL &&
           mano_json_fields_read_integer(object, key, key_size, out);
}

bool mano_json_fields_required_boolean(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       bool *out) {
    return member(object, key, key_size) != NULL &&
           mano_json_fields_read_boolean(object, key, key_size, out);
}

bool mano_json_fields_has_integer(const mano_json_t *object, const char *key,
                                  size_t key_size) {
    return mano_json_fields_whole(member(object, key, key_size), NULL);
}

bool mano_json_fields_has_string(const mano_json_t *object, const char *key,
                                 size_t key_size) {
    const mano_json_t *value = member(object, key, key_size);
    return value != NULL && value->kind == MANO_JSON_STRING;
}

bool mano_json_fields_has_boolean(const mano_json_t *object, const char *key,
                                  size_t key_size) {
    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL) {
        return false;
    }

    return value->kind == MANO_JSON_BOOL || mano_json_fields_whole(value, NULL);
}

uint64_t mano_json_fields_unsigned_value(const mano_json_t *value) {
    const int64_t whole = signed_value(value, 0);
    return whole < 0 ? 0U : (uint64_t)whole;
}

uint64_t mano_json_fields_unsigned_or(const mano_json_t *object,
                                      const char *key, size_t key_size,
                                      uint64_t fallback) {
    const mano_json_t *value = member(object, key, key_size);
    return value == NULL ? fallback : mano_json_fields_unsigned_value(value);
}

int64_t mano_json_fields_integer_or(const mano_json_t *object, const char *key,
                                    size_t key_size, int64_t fallback) {
    const mano_json_t *value = member(object, key, key_size);
    return value == NULL ? fallback : signed_value(value, fallback);
}

uint32_t mano_json_fields_uint32_or(const mano_json_t *object, const char *key,
                                    size_t key_size, uint32_t fallback) {
    const uint64_t value =
        mano_json_fields_unsigned_or(object, key, key_size, fallback);

    return value > UINT32_MAX ? UINT32_MAX : (uint32_t)value;
}

int32_t mano_json_fields_int32_or(const mano_json_t *object, const char *key,
                                  size_t key_size, int32_t fallback) {
    const int64_t value =
        mano_json_fields_integer_or(object, key, key_size, fallback);

    if (value < INT32_MIN) {
        return INT32_MIN;
    }

    return value > INT32_MAX ? INT32_MAX : (int32_t)value;
}

uint16_t mano_json_fields_uint16_or(const mano_json_t *object, const char *key,
                                    size_t key_size, uint16_t fallback) {
    const uint64_t value =
        mano_json_fields_unsigned_or(object, key, key_size, fallback);

    return value > UINT16_MAX ? UINT16_MAX : (uint16_t)value;
}

uint8_t mano_json_fields_byte_value(const mano_json_t *value,
                                    uint8_t fallback) {
    int64_t whole = 0;

    if (!mano_json_fields_whole(value, &whole)) {
        return fallback;
    }

    if (whole < 0) {
        return 0U;
    }

    return whole > 255 ? 255U : (uint8_t)whole;
}

uint8_t mano_json_fields_byte_or(const mano_json_t *object, const char *key,
                                 size_t key_size, uint8_t fallback) {
    const mano_json_t *value = member(object, key, key_size);

    return value == NULL ? fallback
                         : mano_json_fields_byte_value(value, fallback);
}

bool mano_json_fields_boolean_value(const mano_json_t *value, bool fallback) {
    bool boolean = false;

    if (value != NULL && bool_of(value, &boolean)) {
        return boolean;
    }

    int64_t whole = 0;

    if (mano_json_fields_whole(value, &whole)) {
        // Every other reader sees a non-zero number as a value, so a negative
        // one reads true here too.
        return whole != 0;
    }

    return fallback;
}

bool mano_json_fields_boolean_or(const mano_json_t *object, const char *key,
                                 size_t key_size, bool fallback) {
    const mano_json_t *value = member(object, key, key_size);

    return value == NULL ? fallback
                         : mano_json_fields_boolean_value(value, fallback);
}

mano_status_t mano_json_fields_text_or(const mano_json_t *object,
                                       const char *key, size_t key_size,
                                       char **out) {
    if (out == NULL || (key == NULL && key_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const mano_json_t *value = member(object, key, key_size);

    if (value == NULL || value->kind != MANO_JSON_STRING) {
        mano_text_release(out);
        return MANO_OK;
    }

    return mano_text_assign(out, value->text, value->text_size);
}
