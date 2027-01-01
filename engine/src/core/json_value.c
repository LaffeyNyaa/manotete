#include <locale.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/text.h"

// An object member keeps the copied key beside the child it owns, so a node
// knows its own name without a separate member type.
static mano_json_t *node_new(mano_json_kind_t kind) {
    mano_json_t *node = calloc(1U, sizeof(*node));

    if (node == NULL) {
        return NULL;
    }

    node->kind = kind;
    return node;
}

mano_json_t *mano_json_create_null(void) { return node_new(MANO_JSON_NULL); }

mano_json_t *mano_json_create_bool(bool value) {
    mano_json_t *node = node_new(MANO_JSON_BOOL);

    if (node != NULL) {
        node->value.boolean = value;
    }

    return node;
}

mano_json_t *mano_json_create_number(double value) {
    mano_json_t *node = node_new(MANO_JSON_NUMBER);

    if (node != NULL) {
        node->value.number = value;
    }

    return node;
}

mano_json_t *mano_json_create_array(void) { return node_new(MANO_JSON_ARRAY); }

mano_json_t *mano_json_create_object(void) {
    return node_new(MANO_JSON_OBJECT);
}

// Copies `size` bytes as a NUL-terminated block; NULL when allocation fails.

mano_json_t *mano_json_create_string(const char *text, size_t size) {
    if (text == NULL && size != 0U) {
        return NULL;
    }

    mano_json_t *node = node_new(MANO_JSON_STRING);

    if (node == NULL) {
        return NULL;
    }

    node->text = mano_text_duplicate(text, size);

    if (node->text == NULL) {
        free(node);
        return NULL;
    }

    node->text_size = size;

    return node;
}

void mano_json_destroy(mano_json_t *value) {
    while (value != NULL) {
        mano_json_t *next = value->next;

        mano_json_destroy(value->child);
        free(value->key);
        free(value->text);
        free(value);
        value = next;
    }
}

const mano_json_t *mano_json_get(const mano_json_t *object, const char *key,
                                 size_t key_size) {
    if (object == NULL || object->kind != MANO_JSON_OBJECT ||
        (key == NULL && key_size != 0U)) {
        return NULL;
    }

    for (const mano_json_t *member = object->child; member != NULL;
         member = member->next) {
        if (member->key != NULL && member->key_size == key_size &&
            memcmp(member->key, key, key_size) == 0) {
            return member;
        }
    }

    return NULL;
}

bool mano_json_has(const mano_json_t *object, const char *key,
                   size_t key_size) {
    return mano_json_get(object, key, key_size) != NULL;
}

// Appends `child` to the sibling chain ending at `head`.
static void node_link(mano_json_t **head, mano_json_t *child) {
    while (*head != NULL) {
        head = &(*head)->next;
    }

    *head = child;
}

mano_status_t mano_json_set(mano_json_t *object, const char *key,
                            size_t key_size, mano_json_t *child) {
    if (object == NULL || object->kind != MANO_JSON_OBJECT || child == NULL ||
        child == object || child->next != NULL ||
        (key == NULL && key_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *member = object->child;

    while (member != NULL) {
        if (member->key != NULL && member->key_size == key_size &&
            memcmp(member->key, key, key_size) == 0) {
            break;
        }

        member = member->next;
    }

    char *name = mano_text_duplicate(key, key_size);

    if (name == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (child == member) {
        free(name);
        return MANO_OK;
    }

    // The chain is walked again to reach the slot that holds the replaced
    // member, so the new member takes its position instead of one after it.
    mano_json_t **link = &object->child;

    while (*link != member) {
        link = &(*link)->next;
    }

    child->key = name;
    child->key_size = key_size;

    if (member == NULL) {
        child->next = NULL;
        *link = child;
        return MANO_OK;
    }

    child->next = member->next;
    member->next = NULL;
    *link = child;
    mano_json_destroy(member);

    return MANO_OK;
}

mano_status_t mano_json_array_push(mano_json_t *array, mano_json_t *child) {
    if (array == NULL || array->kind != MANO_JSON_ARRAY || child == NULL ||
        child->next != NULL) {
        return MANO_ERR_INVALID;
    }

    node_link(&array->child, child);
    return MANO_OK;
}

mano_status_t mano_json_set_owned(mano_json_t *object, const char *key,
                                  mano_json_t *child) {
    if (child == NULL) {
        return MANO_ERR_INVALID;
    }

    if (key == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        if (child != object) {
            mano_json_destroy(child);
        }

        return key == NULL ? MANO_ERR_INVALID : MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

mano_status_t mano_json_set_string(mano_json_t *object, const char *key,
                                   const char *text) {
    const char *value = text != NULL ? text : "";

    return mano_json_set_owned(object, key,
                               mano_json_create_string(value, strlen(value)));
}

mano_status_t mano_json_set_number(mano_json_t *object, const char *key,
                                   double value) {
    return mano_json_set_owned(object, key, mano_json_create_number(value));
}

mano_status_t mano_json_set_bool(mano_json_t *object, const char *key,
                                 bool value) {
    return mano_json_set_owned(object, key, mano_json_create_bool(value));
}

mano_status_t mano_json_array_push_owned(mano_json_t *array,
                                         mano_json_t *child) {
    if (child == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mano_json_array_push(array, child) != MANO_OK) {
        mano_json_destroy(child);
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

// The decimal separator of the active C locale, so a document written under a
// comma locale still parses as JSON.
static size_t decimal_separator(char *out) {
    const struct lconv *conventions = localeconv();

    if (conventions == NULL || conventions->decimal_point == NULL) {
        return 0U;
    }

    const size_t length = strlen(conventions->decimal_point);

    if (length >= 8U) {
        return 0U;
    }

    memcpy(out, conventions->decimal_point, length);
    out[length] = '\0';
    return length;
}

mano_status_t mano_json_number_parse(const char *text, size_t size,
                                     double *out) {
    if (text == NULL || out == NULL || size == 0U) {
        return MANO_ERR_INVALID;
    }

    char separator[8];
    const size_t separator_size = decimal_separator(separator);

    char *buffer =
        malloc(size * (separator_size == 0U ? 1U : separator_size) + 1U);

    if (buffer == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t cursor = 0U;

    for (size_t index = 0U; index < size; ++index) {
        if (text[index] == '.') {
            if (separator_size != 0U) {
                memcpy(buffer + cursor, separator, separator_size);
                cursor += separator_size;
            }

            continue;
        }

        buffer[cursor] = text[index];
        cursor += 1U;
    }

    buffer[cursor] = '\0';

    char *end = NULL;
    const double value = strtod(buffer, &end);
    const bool whole = end == buffer + cursor;

    const mano_status_t status =
        whole && isfinite(value) ? MANO_OK : MANO_ERR_PARSE;

    if (status == MANO_OK) {
        *out = value;
    }

    free(buffer);
    return status;
}

// A candidate is accepted only when reading it back yields the same double, so
// the shortest candidate that passes is also the one that round-trips.
static bool number_round_trips(const char *text, double value) {
    double parsed = 0.0;

    if (mano_json_number_parse(text, strlen(text), &parsed) != MANO_OK) {
        return false;
    }

    return parsed == value;
}

// A JSON exponent spells its sign and never pads the digits, so `1e+06`
// becomes `1e6` and `1e-07` becomes `1e-7`.
static void tighten_exponent(char *candidate) {
    for (size_t index = 0U; candidate[index] != '\0'; ++index) {
        if (candidate[index] != 'e') {
            continue;
        }

        const size_t sign = index + 1U;

        if (candidate[sign] != '+' && candidate[sign] != '-') {
            continue;
        }

        if (candidate[sign] == '+') {
            memmove(candidate + sign, candidate + sign + 1U,
                    strlen(candidate + sign));
        }

        // A one-digit exponent is the shortest JSON spelling (`1e-7`).
        size_t digits = index + 2U;
        const size_t length = strlen(candidate);

        if (digits < length && candidate[digits] == '0' &&
            digits + 1U < length) {
            memmove(candidate + digits, candidate + digits + 1U,
                    length - digits);
        }

        return;
    }
}

mano_text_result_t mano_json_number_format(double value) {
    if (!isfinite(value)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    char candidate[40];

    if (value == 0.0) {
        char *text = mano_text_duplicate("0", 1U);
        return text == NULL ? (mano_text_result_t){MANO_ERR_ALLOC, NULL}
                            : (mano_text_result_t){MANO_OK, text};
    }

    // An exactly representable integer large enough that a fraction is not in
    // play keeps its plain spelling, so a document never shows `3.0` or
    // `3e+00`.
    if (value > -1.0e17 && value < 1.0e17 && (double)(int64_t)value == value) {
        const int written =
            snprintf(candidate, sizeof(candidate), "%.0f", value);

        if (written > 0 && (size_t)written < sizeof(candidate) &&
            number_round_trips(candidate, value)) {
            char *text = mano_text_duplicate(candidate, (size_t)written);
            return text == NULL ? (mano_text_result_t){MANO_ERR_ALLOC, NULL}
                                : (mano_text_result_t){MANO_OK, text};
        }
    }

    // 17 significant digits always round-trip for a double; trying the shorter
    // widths first yields the shortest spelling that still does.
    for (size_t digits = 15U; digits <= 17U; ++digits) {
        const int written =
            snprintf(candidate, sizeof(candidate), "%.*g", (int)digits, value);

        if (written <= 0 || (size_t)written >= sizeof(candidate)) {
            continue;
        }

        if (!number_round_trips(candidate, value)) {
            continue;
        }

        tighten_exponent(candidate);

        char *text = mano_text_duplicate(candidate, strlen(candidate));

        return text == NULL ? (mano_text_result_t){MANO_ERR_ALLOC, NULL}
                            : (mano_text_result_t){MANO_OK, text};
    }

    return (mano_text_result_t){MANO_ERR_INVALID, NULL};
}
