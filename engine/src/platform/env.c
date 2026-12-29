#include "manotete/engine/platform/env.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

static mano_text_result_t make_result(mano_status_t status, char *text) {
    mano_text_result_t result = {status, text};
    return result;
}

mano_text_result_t mano_env_read(const char *name, size_t name_size,
                                 bool *found) {
    if (found != NULL) {
        *found = false;
    }

    if (name == NULL || name_size == 0U) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    // SDL needs a NUL-terminated key, so the borrowed bytes are copied first.
    char *key = malloc(name_size + 1U);

    if (key == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    memcpy(key, name, name_size);
    key[name_size] = '\0';

    // SDL_getenv reads SDL's cached environment under its own lock and the
    // value is copied before the next call, so no lookup can race another.
    const char *raw = SDL_getenv(key);

    free(key);

    if (raw == NULL) {
        char *empty = malloc(1U);

        if (empty == NULL) {
            return make_result(MANO_ERR_ALLOC, NULL);
        }

        empty[0] = '\0';
        return make_result(MANO_OK, empty);
    }

    const size_t size = strlen(raw);
    char *text = malloc(size + 1U);

    if (text == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    memcpy(text, raw, size + 1U);

    if (found != NULL) {
        *found = true;
    }

    return make_result(MANO_OK, text);
}
