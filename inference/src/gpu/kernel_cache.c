#include "manotete/inference/gpu/kernel_cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/gpu/backend.h"
#include "manotete/inference/gpu/cache.h"
#include "manotete/inference/gpu/cache_store.h"

#define MANO_INFER_META_NAME "kernels.meta"
#define MANO_INFER_BLOB_MAGIC 0x4d414e4fU
#define MANO_INFER_BLOB_VERSION 1U
#define MANO_INFER_BLOB_HEADER_SIZE 16U

struct mano_infer_kernel_cache {
    char *directory;
    bool valid;
};

static void encode_blob_header(uint32_t format, uint32_t size,
                               uint8_t out[MANO_INFER_BLOB_HEADER_SIZE]) {
    const uint32_t fields[4] = {MANO_INFER_BLOB_MAGIC, MANO_INFER_BLOB_VERSION,
                                format, size};

    for (size_t field = 0U; field < 4U; ++field) {
        for (size_t byte = 0U; byte < 4U; ++byte) {
            out[(field * 4U) + byte] =
                (uint8_t)((fields[field] >> (byte * 8U)) & 0xffU);
        }
    }
}

static uint32_t read_little_endian(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8U) |
           ((uint32_t)bytes[2] << 16U) | ((uint32_t)bytes[3] << 24U);
}

static void format_meta(uint64_t fingerprint, char *out, size_t capacity) {
    (void)snprintf(out, capacity, "%s %016llx\n",
                   MANO_INFER_SHADER_CACHE_FORMAT,
                   (unsigned long long)fingerprint);
}

static char *kernel_file_name(const char *directory, const char *name) {
    const size_t length = strlen(name);
    char *stem = malloc(length + 10U);
    char *path = NULL;

    if (stem == NULL) {
        return NULL;
    }

    memcpy(stem, "k_", 2U);
    memcpy(stem + 2U, name, length);
    memcpy(stem + 2U + length, ".bin", 5U);
    path = mano_infer_cache_join(directory, stem);
    free(stem);
    return path;
}

mano_infer_kernel_cache_t *mano_infer_kernel_cache_create(void) {
    struct mano_infer_kernel_cache *cache = calloc(1U, sizeof(*cache));

    if (cache != NULL) {
        cache->directory = mano_infer_cache_store_directory();
    }

    return cache;
}

void mano_infer_kernel_cache_destroy(mano_infer_kernel_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    free(cache->directory);
    free(cache);
}

mano_status_t mano_infer_kernel_cache_load(mano_infer_kernel_cache_t *cache,
                                           uint64_t fingerprint) {
    if (cache == NULL || cache->directory == NULL ||
        cache->directory[0] == '\0') {
        return MANO_ERR_INVALID;
    }

    char *meta_path =
        mano_infer_cache_join(cache->directory, MANO_INFER_META_NAME);

    uint8_t *meta = NULL;
    size_t size = 0U;
    char expected[64];

    format_meta(fingerprint, expected, sizeof(expected));

    const mano_status_t read =
        meta_path != NULL ? mano_infer_cache_store_read(meta_path, &meta, &size)
                          : MANO_ERR_ALLOC;

    free(meta_path);

    if (read == MANO_OK) {
        const size_t expected_size = strlen(expected);

        cache->valid =
            size == expected_size && memcmp(meta, expected, expected_size) == 0;
    }

    free(meta);
    return cache->valid ? MANO_OK : MANO_ERR_NOT_FOUND;
}

void mano_infer_kernel_cache_store(mano_infer_kernel_cache_t *cache,
                                   mano_infer_backend_state_t *state,
                                   const mano_infer_kernel_t *kernels,
                                   size_t kernel_count, uint64_t fingerprint) {
    if (cache == NULL || cache->directory == NULL ||
        cache->directory[0] == '\0' ||
        mano_infer_cache_store_make_directory(cache->directory) != MANO_OK) {
        return;
    }

    bool stored = true;

    if (mano_infer_backend_ops.kernel_binary_export != NULL) {
        for (size_t i = 0U; i < kernel_count; ++i) {
            const mano_infer_kernel_t *entry = &kernels[i];

            if (entry->from_cache || entry->shader == NULL) {
                continue;
            }

            void *exported = NULL;
            size_t blob_size = 0U;
            uint32_t format = 0U;

            if (mano_infer_backend_ops.kernel_binary_export(
                    state, entry->backend, &exported, &blob_size, &format) !=
                MANO_OK) {
                continue;
            }

            if (blob_size > UINT32_MAX) {
                free(exported);
                stored = false;
                continue;
            }

            char *path =
                kernel_file_name(cache->directory, entry->shader->name);

            uint8_t *buffer = malloc(MANO_INFER_BLOB_HEADER_SIZE + blob_size);

            if (path != NULL && buffer != NULL) {
                encode_blob_header(format, (uint32_t)blob_size, buffer);

                if (blob_size != 0U) {
                    memcpy(buffer + MANO_INFER_BLOB_HEADER_SIZE, exported,
                           blob_size);
                }

                if (mano_infer_cache_store_write(path, buffer,
                                                 MANO_INFER_BLOB_HEADER_SIZE +
                                                     blob_size) != MANO_OK) {
                    stored = false;
                }
            } else {
                stored = false;
            }

            free(path);
            free(buffer);
            free(exported);
        }
    }

    char expected[64];
    format_meta(fingerprint, expected, sizeof(expected));

    char *meta_path =
        mano_infer_cache_join(cache->directory, MANO_INFER_META_NAME);

    if (stored && meta_path != NULL &&
        mano_infer_cache_store_write(meta_path, expected, strlen(expected)) ==
            MANO_OK) {
        cache->valid = true;
    }

    free(meta_path);
}

void *mano_infer_kernel_cache_import(mano_infer_kernel_cache_t *cache,
                                     mano_infer_backend_state_t *state,
                                     const char *name) {
    if (cache == NULL || cache->directory == NULL || !cache->valid ||
        name == NULL || mano_infer_backend_ops.kernel_binary_import == NULL) {
        return NULL;
    }

    char *path = kernel_file_name(cache->directory, name);
    uint8_t *data = NULL;
    size_t size = 0U;
    void *kernel = NULL;

    if (path != NULL &&
        mano_infer_cache_store_read(path, &data, &size) == MANO_OK &&
        size >= MANO_INFER_BLOB_HEADER_SIZE) {
        const uint32_t magic = read_little_endian(data);
        const uint32_t version = read_little_endian(data + 4U);
        const uint32_t format = read_little_endian(data + 8U);
        const uint32_t blob_size = read_little_endian(data + 12U);

        if (magic == MANO_INFER_BLOB_MAGIC &&
            version == MANO_INFER_BLOB_VERSION &&
            (size_t)blob_size == size - MANO_INFER_BLOB_HEADER_SIZE) {
            (void)mano_infer_backend_ops.kernel_binary_import(
                state, format, data + MANO_INFER_BLOB_HEADER_SIZE, blob_size,
                &kernel);
        }
    }

    free(path);
    free(data);
    return kernel;
}

bool mano_infer_kernel_cache_pending(const mano_infer_kernel_cache_t *cache) {
    return cache == NULL || !cache->valid;
}
