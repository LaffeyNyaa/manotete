#include "manotete/game/ui/ui_text.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text.h"

char *mano_ui_text_duplicate(const char *text, size_t size) {
    if (text == NULL) {
        size = 0U;
    }

    return mano_text_duplicate(text, size);
}

bool mano_ui_text_replace(char **slot, const char *text, size_t size) {
    if (slot == NULL) {
        return false;
    }

    char *copy = mano_ui_text_duplicate(text, size);

    if (copy == NULL) {
        return false;
    }

    free(*slot);
    *slot = copy;
    return true;
}

bool mano_ui_text_set(mano_text_buffer_t *buffer, const char *text,
                      size_t size) {
    if (buffer == NULL) {
        return false;
    }

    if (text == NULL) {
        size = 0U;
    }

    const size_t capacity = size + 1U;

    if (capacity > buffer->capacity) {
        char *block = realloc(buffer->data, capacity);

        if (block == NULL) {
            return false;
        }

        buffer->data = block;
        buffer->capacity = capacity;
    }

    if (size > 0U) {
        memcpy(buffer->data, text, size);
    }

    buffer->data[size] = '\0';
    buffer->size = size;
    return true;
}
