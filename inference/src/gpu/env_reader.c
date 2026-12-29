#include "manotete/inference/gpu/env_reader.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

struct mano_infer_env_reader {
    mtx_t mutex;
};

// The process-wide state lives inside one holder returned by a static
// accessor, so no bare mutable global is reachable outside this file.
struct mano_infer_env_reader_holder {
    once_flag once;
    struct mano_infer_env_reader *reader;
};

static struct mano_infer_env_reader_holder *env_reader_holder(void) {
    static struct mano_infer_env_reader_holder holder = {ONCE_FLAG_INIT, NULL};
    return &holder;
}

static void env_reader_init(void) {
    struct mano_infer_env_reader_holder *holder = env_reader_holder();
    struct mano_infer_env_reader *reader = calloc(1U, sizeof(*reader));

    if (reader != NULL && mtx_init(&reader->mutex, mtx_plain) != thrd_success) {
        free(reader);
        reader = NULL;
    }

    holder->reader = reader;
}

mano_infer_env_reader_t *mano_infer_env_reader_instance(void) {
    struct mano_infer_env_reader_holder *holder = env_reader_holder();
    call_once(&holder->once, env_reader_init);
    return holder->reader;
}

char *mano_infer_env_reader_read(mano_infer_env_reader_t *reader,
                                 const char *name) {
    if (reader == NULL || name == NULL) {
        return NULL;
    }

    (void)mtx_lock(&reader->mutex);

    // The gate serializes lookups inside the dll, and the value is copied
    // before it is returned so nothing points into the environment block.
#ifdef _WIN32
    const DWORD length = GetEnvironmentVariableA(name, NULL, 0U);
    char *value = NULL;

    if (length > 1U) {
        value = malloc((size_t)length);

        if (value != NULL) {
            const DWORD written = GetEnvironmentVariableA(name, value, length);

            if (written == 0U || written >= length) {
                free(value);
                value = NULL;
            }
        }
    }
#else
    const char *raw = getenv(name);
    char *value = NULL;

    if (raw != NULL) {
        const size_t length = strlen(raw);
        value = malloc(length + 1U);

        if (value != NULL) {
            memcpy(value, raw, length + 1U);
        }
    }
#endif

    (void)mtx_unlock(&reader->mutex);
    return value;
}
