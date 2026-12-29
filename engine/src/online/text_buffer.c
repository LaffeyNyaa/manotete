#include "manotete/engine/online/text_buffer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"

// Smallest block reserve hands out, so a buffer built one byte at a time does
// not reallocate on every append.
static const size_t INITIAL_CAPACITY = 32U;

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

mano_status_t mano_online_text_buffer_reserve(mano_online_text_buffer_t *buffer,
                                              size_t extra) {
    if (buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    // The terminator is part of the total, so a size that leaves no room for it
    // would wrap.
    if (extra > SIZE_MAX - buffer->count - 1U) {
        return MANO_ERR_RANGE;
    }

    const size_t needed = buffer->count + extra + 1U;

    if (needed <= buffer->capacity) {
        return MANO_OK;
    }

    size_t capacity =
        buffer->capacity == 0U ? INITIAL_CAPACITY : buffer->capacity;

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2U) {
            capacity = needed;
            break;
        }

        capacity *= 2U;
    }

    char *grown = realloc(buffer->data, capacity);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (buffer->data == NULL) {
        grown[0] = '\0';
    }

    buffer->data = grown;
    buffer->capacity = capacity;
    return MANO_OK;
}

mano_status_t mano_online_text_buffer_add(mano_online_text_buffer_t *buffer,
                                          const char *text, size_t size) {
    if (buffer == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const mano_status_t status = mano_online_text_buffer_reserve(buffer, size);

    if (status != MANO_OK) {
        return status;
    }

    if (size != 0U) {
        memcpy(buffer->data + buffer->count, text, size);
    }

    buffer->count += size;
    buffer->data[buffer->count] = '\0';
    return MANO_OK;
}

mano_status_t
mano_online_text_buffer_add_char(mano_online_text_buffer_t *buffer,
                                 char character) {
    if (buffer == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_status_t status = mano_online_text_buffer_reserve(buffer, 1U);

    if (status != MANO_OK) {
        return status;
    }

    buffer->data[buffer->count] = character;
    buffer->count += 1U;
    buffer->data[buffer->count] = '\0';
    return MANO_OK;
}

void mano_text_buffer_clear(mano_online_text_buffer_t *buffer) {
    if (buffer == NULL) {
        return;
    }

    buffer->count = 0U;

    if (buffer->data != NULL && buffer->capacity != 0U) {
        buffer->data[0] = '\0';
    }
}

char *mano_online_text_buffer_take(mano_online_text_buffer_t *buffer) {
    if (buffer == NULL) {
        return NULL;
    }

    if (buffer->data == NULL) {
        char *empty = malloc(1U);

        if (empty == NULL) {
            return NULL;
        }

        empty[0] = '\0';
        return empty;
    }

    char *text = buffer->data;
    buffer->data = NULL;
    buffer->count = 0U;
    buffer->capacity = 0U;
    return text;
}

void mano_online_text_buffer_destroy(mano_online_text_buffer_t *buffer) {
    if (buffer == NULL) {
        return;
    }

    free(buffer->data);
    buffer->data = NULL;
    buffer->count = 0U;
    buffer->capacity = 0U;
}

bool mano_text_equals_literal(const char *text, size_t size,
                              const char *literal) {
    if (literal == NULL) {
        return false;
    }

    const size_t literal_size = strlen(literal);

    if (size != literal_size) {
        return false;
    }

    if (size == 0U) {
        return true;
    }

    if (text == NULL) {
        return false;
    }

    return memcmp(text, literal, size) == 0;
}
