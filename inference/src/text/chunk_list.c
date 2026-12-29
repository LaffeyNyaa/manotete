#include "manotete/inference/text/chunk_list.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

void mano_text_chunk_list_clear(mano_text_chunk_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->starts);
    free(list->ends);
    list->starts = NULL;
    list->ends = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_status_t mano_text_chunk_list_push(mano_text_chunk_list_t *list,
                                        uint64_t start, uint64_t end) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 16U : list->capacity * 2U;

        if (capacity < list->capacity ||
            capacity > SIZE_MAX / sizeof(uint64_t)) {
            return MANO_ERR_ALLOC;
        }

        uint64_t *starts =
            (uint64_t *)realloc(list->starts, capacity * sizeof(uint64_t));

        if (starts == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->starts = starts;

        uint64_t *ends =
            (uint64_t *)realloc(list->ends, capacity * sizeof(uint64_t));

        if (ends == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->ends = ends;
        list->capacity = capacity;
    }

    list->starts[list->count] = start;
    list->ends[list->count] = end;
    list->count++;
    return MANO_OK;
}
