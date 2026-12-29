#include "manotete/game/about/embedded_documents.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/raw_zlib.h"
#include "manotete/game/about/licenses_embedded.h"

struct mano_about_embedded_documents {
    uint8_t *arena;
    size_t arena_size;
    bool failed;
};

static const mano_about_embedded_license_t *find_entry(const char *file,
                                                       size_t file_size) {
    for (size_t index = 0U; index < mano_about_embedded_license_count;
         ++index) {
        const mano_about_embedded_license_t *entry =
            &mano_about_embedded_licenses[index];

        const char *name = entry->file;
        size_t name_size = 0U;

        while (name[name_size] != '\0') {
            ++name_size;
        }

        if (name_size == file_size && memcmp(name, file, file_size) == 0) {
            return entry;
        }
    }

    return NULL;
}

// Inflates the shared arena once; a corrupt blob latches the failure so later
// requests stay cheap and answer absent.
static bool ensure_loaded(mano_about_embedded_documents_t *documents) {
    if (documents->failed) {
        return false;
    }

    if (documents->arena != NULL) {
        return true;
    }

    const mano_bytes_result_t inflated = mano_raw_zlib_inflate(
        mano_about_licenses_blob, (size_t)mano_about_licenses_blob_size,
        (size_t)mano_about_licenses_raw_size);

    if (inflated.status != MANO_OK || inflated.data == NULL) {
        documents->failed = true;
        return false;
    }

    documents->arena = inflated.data;
    documents->arena_size = inflated.size;
    return true;
}

mano_about_embedded_documents_t *mano_about_embedded_documents_create(void) {
    return calloc(1U, sizeof(mano_about_embedded_documents_t));
}

void mano_about_embedded_documents_destroy(
    mano_about_embedded_documents_t *documents) {
    if (documents == NULL) {
        return;
    }

    free(documents->arena);
    free(documents);
}

static mano_about_embedded_documents_t *g_instance = NULL;
static once_flag g_instance_once = ONCE_FLAG_INIT;

static void init_instance(void) {
    g_instance = mano_about_embedded_documents_create();
}

mano_about_embedded_documents_t *mano_about_embedded_documents_instance(void) {
    call_once(&g_instance_once, init_instance);
    return g_instance;
}

bool mano_about_embedded_documents_contains(const char *file,
                                            size_t file_size) {
    return file != NULL && find_entry(file, file_size) != NULL;
}

const char *
mano_about_embedded_documents_text(mano_about_embedded_documents_t *documents,
                                   const char *file, size_t file_size,
                                   size_t *size) {
    if (size != NULL) {
        *size = 0U;
    }

    if (documents == NULL || file == NULL || size == NULL) {
        return NULL;
    }

    const mano_about_embedded_license_t *entry = find_entry(file, file_size);

    if (entry == NULL || !ensure_loaded(documents)) {
        return NULL;
    }

    const size_t end = (size_t)entry->offset + (size_t)entry->raw_size;

    if (end > documents->arena_size) {
        return NULL;
    }

    *size = (size_t)entry->raw_size;
    return (const char *)(documents->arena + entry->offset);
}

const char *mano_about_embedded_documents_license_text(const char *file,
                                                       size_t file_size,
                                                       size_t *size) {
    return mano_about_embedded_documents_text(
        mano_about_embedded_documents_instance(), file, file_size, size);
}
