#include "manotete/game/data/text.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"

bool mano_text_is_empty(const char *text) {
    return text == NULL || text[0] == '\0';
}

bool mano_text_equals(const char *text, const char *other, size_t other_size) {
    if (other_size == 0U) {
        return text == NULL || text[0] == '\0';
    }

    if (text == NULL) {
        return false;
    }

    return strlen(text) == other_size && memcmp(text, other, other_size) == 0;
}

bool mano_text_same(const char *left, const char *right) {
    if (left == NULL) {
        return right == NULL || right[0] == '\0';
    }

    if (right == NULL) {
        return left[0] == '\0';
    }

    return strcmp(left, right) == 0;
}

mano_status_t mano_text_copy(const char *text, size_t size, char **out) {
    if (out == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (size == 0U) {
        *out = NULL;
        return MANO_OK;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';
    *out = copy;
    return MANO_OK;
}

mano_status_t mano_text_assign(char **text, const char *value, size_t size) {
    if (text == NULL || (value == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    char *copy = NULL;

    const mano_status_t status = mano_text_copy(value, size, &copy);

    if (status != MANO_OK) {
        return status;
    }

    free(*text);
    *text = copy;
    return MANO_OK;
}

mano_status_t mano_text_clone(const char *source, char **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (source == NULL) {
        return mano_text_copy(NULL, 0U, out);
    }

    return mano_text_copy(source, strlen(source), out);
}

void mano_text_release(char **text) {
    if (text == NULL) {
        return;
    }

    free(*text);
    *text = NULL;
}

mano_status_t mano_text_append(char **text, const char *value, size_t size) {
    if (text == NULL || (value == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (size == 0U) {
        return MANO_OK;
    }

    const size_t old_size = *text != NULL ? strlen(*text) : 0U;
    char *grown = realloc(*text, old_size + size + 1U);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(grown + old_size, value, size);
    grown[old_size + size] = '\0';
    *text = grown;
    return MANO_OK;
}

mano_status_t mano_text_resize(char *text, size_t size) {
    if (text == NULL) {
        return MANO_OK;
    }

    const size_t current = strlen(text);

    if (size >= current) {
        return MANO_OK;
    }

    text[size] = '\0';
    return MANO_OK;
}
