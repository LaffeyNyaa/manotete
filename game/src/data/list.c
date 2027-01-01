#include "manotete/game/data/list.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"

static const size_t LIST_INITIAL_CAPACITY = 4U;

mano_status_t mano_list_reserve(void **items, size_t *capacity, size_t needed,
                                size_t element_size) {
    if (items == NULL || capacity == NULL || element_size == 0U) {
        return MANO_ERR_INVALID;
    }

    if (needed <= *capacity) {
        return MANO_OK;
    }

    size_t grown_capacity = *capacity != 0U ? *capacity : LIST_INITIAL_CAPACITY;

    while (grown_capacity < needed) {
        grown_capacity *= 2U;
    }

    void *grown = realloc(*items, grown_capacity * element_size);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    *items = grown;
    *capacity = grown_capacity;
    return MANO_OK;
}

void mano_list_remove_at(const void *items, size_t *count, size_t index,
                         size_t element_size) {
    if (items == NULL || count == NULL || element_size == 0U ||
        index >= *count) {
        return;
    }

    const size_t tail = *count - index - 1U;

    if (tail != 0U) {
        memmove((char *)items + index * element_size,
                (char *)items + (index + 1U) * element_size,
                tail * element_size);
    }

    *count -= 1U;
}
