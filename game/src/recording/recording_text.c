#include "manotete/game/recording/recording_text.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"

mano_text_result_t mano_recording_text_copy(const char *text, size_t size) {
    if (text == NULL && size != 0U) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return (mano_text_result_t){MANO_OK, copy};
}

mano_text_result_t mano_recording_text_localized(const char *key,
                                                 size_t key_size) {
    const char *text = mano_locale_tr(mano_locale_instance(), key, key_size);

    if (text == NULL) {
        return mano_recording_text_copy(key, key_size);
    }

    return mano_recording_text_copy(text, strlen(text));
}

bool mano_recording_text_fail(char **error, const char *key, size_t key_size) {
    if (error == NULL) {
        return false;
    }

    free(*error);
    *error = NULL;

    mano_text_result_t text = mano_recording_text_localized(key, key_size);

    if (text.status == MANO_OK) {
        *error = text.text;
    }

    return false;
}

void mano_recording_text_list_destroy(mano_recording_text_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_status_t mano_recording_text_list_push(mano_recording_text_list_t *list,
                                            const char *text, size_t size) {
    if (list == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_text_result_t copy = mano_recording_text_copy(text, size);

    if (copy.status != MANO_OK) {
        return copy.status;
    }

    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **items = realloc(list->items, next * sizeof(char *));

        if (items == NULL) {
            free(copy.text);
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = next;
    }

    list->items[list->count++] = copy.text;
    return MANO_OK;
}

mano_status_t
mano_recording_text_list_clone(mano_recording_text_list_t *list,
                               const mano_recording_text_list_t *source) {
    if (list == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_recording_text_list_t result = {0};

    for (size_t index = 0; index < source->count; ++index) {
        if (mano_recording_text_list_push(&result, source->items[index],
                                          strlen(source->items[index])) !=
            MANO_OK) {
            mano_recording_text_list_destroy(&result);
            return MANO_ERR_ALLOC;
        }
    }

    *list = result;
    return MANO_OK;
}
