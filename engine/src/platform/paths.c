#include "manotete/engine/platform/paths.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

static mano_text_result_t make_result(mano_status_t status, char *text) {
    mano_text_result_t result = {status, text};
    return result;
}

mano_text_result_t mano_paths_pref_directory(void) {
    // An empty organisation is the only call that yields a single-level
    // directory on every platform: Windows and Unix append the organisation
    // whenever it is not empty, while Android ignores both arguments entirely.
    // A null organisation crashes the platform backends instead, and an
    // organisation of "Manotete" is what nested the data directory until
    // version 0.3.3.
    char *raw = SDL_GetPrefPath("", "Manotete");

    if (raw == NULL) {
        return make_result(MANO_ERR_IO, NULL);
    }

    const size_t size = strlen(raw);
    char *text = malloc(size + 1U);

    if (text == NULL) {
        SDL_free(raw);
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    memcpy(text, raw, size + 1U);
    SDL_free(raw);
    return make_result(MANO_OK, text);
}
