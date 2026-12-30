#include "manotete/engine/core/text.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

size_t mano_text_length(const char *text, size_t capacity) {
    if (text == NULL) {
        return 0U;
    }

    size_t length = 0U;

    while (length < capacity && text[length] != '\0') {
        ++length;
    }

    return length;
}

char *mano_text_duplicate(const char *text, size_t size) {
    if ((text == NULL && size != 0U) || size == SIZE_MAX) {
        return NULL;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}
