#include "manotete/game/net/net_collections.h"

#include <string.h>

#include "manotete/engine/core/status.h"

char *mano_net_str_dup(const char *text, size_t size) {
    if (text == NULL) {
        size = 0U;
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

void mano_net_str_clear(char **slot) {
    if (slot == NULL) {
        return;
    }

    free(*slot);
    *slot = NULL;
}

mano_status_t mano_net_str_set(char **slot, const char *text, size_t size) {
    if (slot == NULL) {
        return MANO_ERR_INVALID;
    }

    char *copy = mano_net_str_dup(text, size);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    free(*slot);
    *slot = copy;
    return MANO_OK;
}

void mano_net_str_list_destroy(char **items, size_t count) {
    if (items == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        free(items[index]);
    }

    free(items);
}

mano_status_t mano_net_block_alloc(size_t count, size_t size, void **out) {
    if (out == NULL || size == 0U || count > SIZE_MAX / size) {
        return MANO_ERR_INVALID;
    }

    void *block = calloc(count, size);

    if (block == NULL) {
        return MANO_ERR_ALLOC;
    }

    *out = block;
    return MANO_OK;
}

mano_status_t mano_net_byte_list_append(mano_byte_list_t *list,
                                        const void *data, size_t size) {
    if (list == NULL || (data == NULL && size != 0U) ||
        size > SIZE_MAX - list->count) {
        return MANO_ERR_INVALID;
    }

    const size_t needed = list->count + size;

    if (needed > list->capacity) {
        size_t capacity = list->capacity == 0U ? 256U : list->capacity;

        while (capacity < needed) {
            capacity *= 2U;
        }

        uint8_t *grown = realloc(list->items, capacity);

        if (grown == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = grown;
        list->capacity = capacity;
    }

    if (size != 0U) {
        memcpy(list->items + list->count, data, size);
        list->count = needed;
    }

    return MANO_OK;
}

bool mano_net_u32_list_contains(const uint32_t *items, size_t count,
                                uint32_t value) {
    return mano_net_u32_list_index_of(items, count, value) < count;
}

size_t mano_net_u32_list_index_of(const uint32_t *items, size_t count,
                                  uint32_t value) {
    for (size_t index = 0U; index < count; ++index) {
        if (items[index] == value) {
            return index;
        }
    }

    return count;
}
