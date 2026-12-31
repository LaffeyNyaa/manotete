#include "manotete/game/recording/voice_clip_cache.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

#define MANO_VOICE_CACHE_LIMIT 8U

typedef struct mano_voice_cache_entry {
    char *path;
    mano_clip_t *clip;
} mano_voice_cache_entry_t;

struct mano_voice_clip_cache {
    mtx_t mutex;
    mano_voice_cache_entry_t *entries;
    size_t count;
    size_t capacity;
};

static void voice_cache_entry_clear(mano_voice_cache_entry_t *entry) {
    free(entry->path);
    mano_clip_destroy(entry->clip);
    entry->path = NULL;
    entry->clip = NULL;
}

mano_voice_clip_cache_t *mano_voice_clip_cache_create(void) {
    mano_voice_clip_cache_t *cache = calloc(1U, sizeof(*cache));

    if (cache == NULL) {
        return NULL;
    }

    if (mtx_init(&cache->mutex, mtx_plain) != thrd_success) {
        free(cache);
        return NULL;
    }

    return cache;
}

void mano_voice_clip_cache_destroy(mano_voice_clip_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    for (size_t i = 0; i < cache->count; ++i) {
        voice_cache_entry_clear(&cache->entries[i]);
    }

    free(cache->entries);
    mtx_destroy(&cache->mutex);
    free(cache);
}

const mano_clip_t *mano_voice_clip_cache_find(mano_voice_clip_cache_t *cache,
                                              const char *path,
                                              size_t path_size) {
    if (cache == NULL || path == NULL) {
        return NULL;
    }

    (void)mtx_lock(&cache->mutex);
    const mano_clip_t *result = NULL;

    for (size_t i = 0; i < cache->count; ++i) {
        if (strlen(cache->entries[i].path) == path_size &&
            memcmp(cache->entries[i].path, path, path_size) == 0) {
            result = cache->entries[i].clip;
            break;
        }
    }

    (void)mtx_unlock(&cache->mutex);
    return result;
}

void mano_voice_clip_cache_insert(mano_voice_clip_cache_t *cache,
                                  const char *path, size_t path_size,
                                  mano_clip_t *clip) {
    if (cache == NULL || path == NULL) {
        mano_clip_destroy(clip);
        return;
    }

    if (clip == NULL) {
        (void)mtx_lock(&cache->mutex);

        for (size_t i = 0; i < cache->count; ++i) {
            if (strlen(cache->entries[i].path) == path_size &&
                memcmp(cache->entries[i].path, path, path_size) == 0) {
                voice_cache_entry_clear(&cache->entries[i]);

                memmove(&cache->entries[i], &cache->entries[i + 1U],
                        (cache->count - i - 1U) * sizeof(*cache->entries));

                --cache->count;
                break;
            }
        }

        (void)mtx_unlock(&cache->mutex);
        return;
    }

    char *copy = malloc(path_size + 1U);

    if (copy == NULL) {
        mano_clip_destroy(clip);
        return;
    }

    memcpy(copy, path, path_size);
    copy[path_size] = '\0';

    (void)mtx_lock(&cache->mutex);

    for (size_t i = 0; i < cache->count; ++i) {
        if (strcmp(cache->entries[i].path, copy) == 0) {
            mano_clip_destroy(cache->entries[i].clip);
            cache->entries[i].clip = clip;
            free(copy);
            (void)mtx_unlock(&cache->mutex);
            return;
        }
    }

    if (cache->count == cache->capacity) {
        size_t next = cache->capacity == 0U ? MANO_VOICE_CACHE_LIMIT
                                            : cache->capacity * 2U;

        mano_voice_cache_entry_t *entries =
            realloc(cache->entries, next * sizeof(*entries));

        if (entries == NULL) {
            free(copy);
            mano_clip_destroy(clip);
            (void)mtx_unlock(&cache->mutex);
            return;
        }

        cache->entries = entries;
        cache->capacity = next;
    }

    cache->entries[cache->count].path = copy;
    cache->entries[cache->count].clip = clip;
    ++cache->count;

    while (cache->count > MANO_VOICE_CACHE_LIMIT) {
        voice_cache_entry_clear(&cache->entries[0]);

        memmove(&cache->entries[0], &cache->entries[1],
                (cache->count - 1U) * sizeof(*cache->entries));

        --cache->count;
    }

    (void)mtx_unlock(&cache->mutex);
}
