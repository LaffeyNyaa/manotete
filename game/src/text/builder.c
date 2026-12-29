#include "manotete/game/text/builder.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"

static const size_t BUILDER_INITIAL_CAPACITY = 64U;

void mano_text_builder_init(mano_text_builder_t *builder) {
    builder->data = NULL;
    builder->size = 0U;
    builder->capacity = 0U;
}

void mano_text_builder_release(mano_text_builder_t *builder) {
    if (builder == NULL) {
        return;
    }

    free(builder->data);
    mano_text_builder_init(builder);
}

void mano_text_builder_clear(mano_text_builder_t *builder) {
    if (builder == NULL) {
        return;
    }

    builder->size = 0U;

    if (builder->data != NULL) {
        builder->data[0] = '\0';
    }
}

const char *mano_text_builder_text(const mano_text_builder_t *builder) {
    return builder == NULL ? NULL : builder->data;
}

size_t mano_text_builder_size(const mano_text_builder_t *builder) {
    return builder == NULL ? 0U : builder->size;
}

// Grows the block so `extra` more bytes plus the terminator fit; the bytes
// already written are kept.
static mano_status_t builder_reserve(mano_text_builder_t *builder,
                                     size_t extra) {
    const size_t needed = builder->size + extra + 1U;

    if (needed <= builder->capacity) {
        return MANO_OK;
    }

    size_t capacity =
        builder->capacity != 0U ? builder->capacity : BUILDER_INITIAL_CAPACITY;

    while (capacity < needed) {
        capacity *= 2U;
    }

    char *grown = realloc(builder->data, capacity);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    builder->data = grown;
    builder->capacity = capacity;
    builder->data[builder->size] = '\0';
    return MANO_OK;
}

mano_status_t mano_text_builder_append(mano_text_builder_t *builder,
                                       const char *text, size_t size) {
    if (builder == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (size == 0U) {
        return MANO_OK;
    }

    const mano_status_t status = builder_reserve(builder, size);

    if (status != MANO_OK) {
        return status;
    }

    memcpy(builder->data + builder->size, text, size);
    builder->size += size;
    builder->data[builder->size] = '\0';
    return MANO_OK;
}

mano_status_t mano_text_builder_append_cstr(mano_text_builder_t *builder,
                                            const char *text) {
    if (text == NULL) {
        return builder == NULL ? MANO_ERR_INVALID : MANO_OK;
    }

    return mano_text_builder_append(builder, text, strlen(text));
}

mano_status_t mano_text_builder_push(mano_text_builder_t *builder,
                                     char character) {
    return mano_text_builder_append(builder, &character, 1U);
}

void mano_text_builder_pop(mano_text_builder_t *builder) {
    if (builder == NULL || builder->size == 0U) {
        return;
    }

    builder->size -= 1U;
    builder->data[builder->size] = '\0';
}

mano_text_result_t mano_text_builder_finish(mano_text_builder_t *builder) {
    mano_text_result_t result = {MANO_OK, NULL};

    if (builder == NULL) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (builder->data == NULL) {
        result.text = calloc(1U, 1U);

        if (result.text != NULL) {
            return result;
        }

        result.status = MANO_ERR_ALLOC;
        return result;
    }

    result.text = builder->data;
    mano_text_builder_init(builder);
    return result;
}
