#include "manotete/game/item/item_identity.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>
#include <time.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/paths.h"

#define IDENTITY_FILE_NAME "player_identity.txt"
#define IDENTITY_UUID_CAPACITY 64U
#define IDENTITY_UUID_TEXT_SIZE 36U

struct mano_item_identity {
    char *uuid;
};

// Advances the xorshift state; the uuid only has to be unique, never secret.
static uint64_t next_state(uint64_t *state) {
    uint64_t value = *state;

    value ^= value << 13U;
    value ^= value >> 7U;
    value ^= value << 17U;
    *state = value;
    return value;
}

// Seeds the generator from the wall clock, the only entropy the C library
// offers; the uuid only has to keep two machines apart.
static uint64_t seed_state(void) {
    struct timespec now = {0, 0};

    (void)timespec_get(&now, TIME_UTC);

    const uint64_t state = ((uint64_t)now.tv_sec << 32U) ^
                           (uint64_t)now.tv_nsec ^ (uint64_t)clock();

    return state != 0U ? state : 0x9E3779B97F4A7C15ULL;
}

// Formats 128 random bits as a version 4 UUID in the canonical lowercase form.
static void generate_uuid(char out[IDENTITY_UUID_TEXT_SIZE + 1U]) {
    uint64_t state = seed_state();
    const uint64_t high = next_state(&state);
    const uint64_t low = next_state(&state);

    const uint64_t versioned =
        (high & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;

    const uint64_t variant =
        (low & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;

    (void)snprintf(
        out, IDENTITY_UUID_TEXT_SIZE + 1U, "%08x-%04x-%04x-%04x-%012llx",
        (unsigned int)(uint32_t)(versioned >> 32U),
        (unsigned int)((versioned >> 16U) & 0xFFFFU),
        (unsigned int)(versioned & 0xFFFFU), (unsigned int)(variant >> 48U),
        (unsigned long long)(variant & 0xFFFFFFFFFFFFULL));
}

static bool is_trailing_space(char character) {
    return character == '\n' || character == '\r' || character == ' ' ||
           character == '\t';
}

// Reads the stored identity and keeps it only when it trims to 1..64 bytes.
static char *read_stored_uuid(const char *path, size_t path_size) {
    bool exists = false;

    if (mano_file_io_exists(path, path_size, &exists) != MANO_OK || !exists) {
        return NULL;
    }

    const mano_text_result_t stored = mano_file_io_read_text(path, path_size);

    if (stored.status != MANO_OK || stored.text == NULL) {
        free(stored.text);
        return NULL;
    }

    size_t length = strlen(stored.text);

    while (length > 0U && is_trailing_space(stored.text[length - 1U])) {
        length -= 1U;
    }

    if (length == 0U || length > IDENTITY_UUID_CAPACITY) {
        free(stored.text);
        return NULL;
    }

    char *kept = malloc(length + 1U);

    if (kept == NULL) {
        free(stored.text);
        return NULL;
    }

    memcpy(kept, stored.text, length);
    kept[length] = '\0';
    free(stored.text);
    return kept;
}

mano_status_t mano_item_identity_create(mano_item_identity_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_text_result_t directory = mano_paths_pref_directory();

    if (directory.status != MANO_OK || directory.text == NULL) {
        const mano_status_t status =
            directory.status != MANO_OK ? directory.status : MANO_ERR_IO;

        free(directory.text);
        return status;
    }

    const mano_text_result_t path =
        mano_file_join(directory.text, strlen(directory.text),
                       IDENTITY_FILE_NAME, sizeof(IDENTITY_FILE_NAME) - 1U);

    free(directory.text);

    if (path.status != MANO_OK || path.text == NULL) {
        const mano_status_t status =
            path.status != MANO_OK ? path.status : MANO_ERR_IO;

        free(path.text);
        return status;
    }

    const size_t path_size = strlen(path.text);
    mano_item_identity_t *identity = calloc(1U, sizeof(mano_item_identity_t));

    if (identity == NULL) {
        free(path.text);
        return MANO_ERR_ALLOC;
    }

    identity->uuid = read_stored_uuid(path.text, path_size);
    mano_status_t status = MANO_OK;

    if (identity->uuid == NULL) {
        char generated[IDENTITY_UUID_TEXT_SIZE + 1U];

        generate_uuid(generated);
        identity->uuid = malloc(IDENTITY_UUID_TEXT_SIZE + 1U);

        if (identity->uuid == NULL) {
            status = MANO_ERR_ALLOC;
        } else {
            memcpy(identity->uuid, generated, IDENTITY_UUID_TEXT_SIZE + 1U);

            status = mano_file_io_write_atomic_text(
                path.text, path_size, identity->uuid, IDENTITY_UUID_TEXT_SIZE);
        }
    }

    free(path.text);

    if (status != MANO_OK) {
        mano_item_identity_destroy(identity);
        return status;
    }

    *out = identity;
    return MANO_OK;
}

void mano_item_identity_destroy(mano_item_identity_t *identity) {
    if (identity == NULL) {
        return;
    }

    free(identity->uuid);
    free(identity);
}

static once_flag *instance_once(void) {
    static once_flag once = ONCE_FLAG_INIT;
    return &once;
}

static mano_item_identity_t **instance_slot(void) {
    static mano_item_identity_t *identity = NULL;
    return &identity;
}

static void init_instance(void) {
    (void)mano_item_identity_create(instance_slot());
}

mano_item_identity_t *mano_item_identity_instance(void) {
    call_once(instance_once(), init_instance);
    return *instance_slot();
}

const char *mano_item_identity_uuid(const mano_item_identity_t *identity) {
    if (identity == NULL || identity->uuid == NULL) {
        return "";
    }

    return identity->uuid;
}
