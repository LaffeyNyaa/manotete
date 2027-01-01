#include "manotete/game/core/text_list.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"

void mano_text_list_init(mano_text_list_t *list) {
    if (list != NULL) {
        memset(list, 0, sizeof(*list));
    }
}

void mano_text_list_destroy(mano_text_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_text_list_clear(mano_text_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    list->count = 0U;
}

mano_status_t mano_text_list_push(mano_text_list_t *list, const char *text,
                                  size_t size) {
    if (list == NULL || (text == NULL && size > 0U)) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **items = realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    list->items[list->count++] = copy;
    return MANO_OK;
}

bool mano_text_list_contains(const mano_text_list_t *list, const char *text,
                             size_t size) {
    if (list == NULL || text == NULL) {
        return false;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        if (strlen(list->items[index]) == size &&
            memcmp(list->items[index], text, size) == 0) {
            return true;
        }
    }

    return false;
}

bool mano_text_list_has_other(const mano_text_list_t *list, const char *except,
                              size_t except_size) {
    if (list == NULL) {
        return false;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        if (except != NULL && strlen(list->items[index]) == except_size &&
            memcmp(list->items[index], except, except_size) == 0) {
            continue;
        }

        return true;
    }

    return false;
}

void mano_text_list_remove_at(mano_text_list_t *list, size_t index) {
    if (list == NULL || index >= list->count) {
        return;
    }

    free(list->items[index]);

    memmove(&list->items[index], &list->items[index + 1U],
            (list->count - index - 1U) * sizeof(*list->items));

    --list->count;
}
