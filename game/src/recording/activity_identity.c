#include "manotete/game/recording/activity_identity.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/file.h"

// The process token lives in SDL's process environment instead of a mutable
// file-scope static, so two instances sharing one recordings folder never
// believe they hold each other's recording.
#define MANO_ACTIVITY_TOKEN_ENV "MANOTETE_RECORDING_ACTIVITY_TOKEN"

const char *mano_activity_identity_token(size_t *token_size) {
    SDL_Environment *env = SDL_GetEnvironment();

    if (env == NULL) {
        if (token_size != NULL) {
            *token_size = 0U;
        }

        return "";
    }

    const char *token =
        SDL_GetEnvironmentVariable(env, MANO_ACTIVITY_TOKEN_ENV);

    if (token == NULL || token[0] == '\0') {
        mano_text_result_t fresh = mano_file_random_token(8U);

        if (fresh.status != MANO_OK) {
            if (token_size != NULL) {
                *token_size = 0U;
            }

            return "";
        }

        if (!SDL_SetEnvironmentVariable(env, MANO_ACTIVITY_TOKEN_ENV,
                                        fresh.text, false)) {
            free(fresh.text);

            if (token_size != NULL) {
                *token_size = 0U;
            }

            return "";
        }

        token = SDL_GetEnvironmentVariable(env, MANO_ACTIVITY_TOKEN_ENV);
        free(fresh.text);
    }

    if (token == NULL) {
        if (token_size != NULL) {
            *token_size = 0U;
        }

        return "";
    }

    if (token_size != NULL) {
        *token_size = strlen(token);
    }

    return token;
}
