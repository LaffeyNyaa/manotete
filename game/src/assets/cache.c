#include "manotete/game/assets/cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file.h"

enum {
    MANO_ASSET_CACHE_WORKER_COUNT = 3,
    MANO_ASSET_CACHE_MAX_IN_FLIGHT = 4,
    MANO_ASSET_CACHE_UPLOADS_PER_FRAME = 4,
    MANO_ASSET_CACHE_UPLOAD_BUDGET_US = 4000,
    MANO_ASSET_CACHE_MAX_ATTEMPTS = 3,
    MANO_ASSET_CACHE_RETRY_MS = 500,
};

typedef struct asset_entry {
    char *path;
    mano_texture_id_t texture;
    uint8_t attempts;
    bool queued;
    uint64_t retry_ticks;
    uint32_t serial;
} asset_entry_t;

typedef struct asset_job {
    struct mano_asset_cache *cache;
    char *path;
    char *load_path;
    uint32_t serial;
    mano_image_t *image;
    bool ok;
} asset_job_t;

struct mano_asset_cache {
    mano_renderer_t *gpu;
    mano_task_pool_t *tasks;
    char *root_dir;
    size_t root_dir_size;
    asset_entry_t *entries;
    size_t entry_count;
    size_t entry_capacity;
    asset_job_t **waiting;
    size_t waiting_count;
    size_t waiting_capacity;
    asset_job_t **done;
    size_t done_count;
    size_t done_capacity;
    char **retry_paths;
    size_t retry_count;
    size_t retry_capacity;
    uint32_t serial_counter;
    uint32_t in_flight;
};

static bool cache_grow(void **items, size_t *capacity, size_t needed,
                       size_t element_size) {
    if (needed <= *capacity) {
        return true;
    }

    size_t next = *capacity == 0U ? 8U : *capacity * 2U;

    while (next < needed) {
        next *= 2U;
    }

    if (next > (SIZE_MAX / element_size)) {
        return false;
    }

    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return false;
    }

    *items = block;
    *capacity = next;
    return true;
}

static void job_destroy(asset_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->path);
    free(job->load_path);
    mano_image_destroy(job->image);
    free(job);
}

static bool path_is_absolute(const char *path, size_t size) {
    if (path == NULL || size == 0U) {
        return false;
    }

    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }

    return size >= 3U && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
}

static char *resolve_load_path(const mano_asset_cache_t *cache,
                               const char *path, size_t path_size) {
    if (cache->root_dir == NULL || cache->root_dir_size == 0U ||
        path_is_absolute(path, path_size)) {
        char *copy = malloc(path_size + 1U);

        if (copy != NULL) {
            memcpy(copy, path, path_size);
            copy[path_size] = '\0';
        }

        return copy;
    }

    const mano_text_result_t joined =
        mano_file_join(cache->root_dir, cache->root_dir_size, path, path_size);

    if (joined.status != MANO_OK) {
        free(joined.text);
        return NULL;
    }

    return joined.text;
}

static asset_entry_t *cache_find(mano_asset_cache_t *cache, const char *path,
                                 size_t path_size) {
    for (size_t index = 0U; index < cache->entry_count; ++index) {
        asset_entry_t *entry = &cache->entries[index];

        if (strlen(entry->path) == path_size &&
            memcmp(entry->path, path, path_size) == 0) {
            return entry;
        }
    }

    return NULL;
}

static const asset_entry_t *cache_find_const(const mano_asset_cache_t *cache,
                                             const char *path,
                                             size_t path_size) {
    for (size_t index = 0U; index < cache->entry_count; ++index) {
        const asset_entry_t *entry = &cache->entries[index];

        if (strlen(entry->path) == path_size &&
            memcmp(entry->path, path, path_size) == 0) {
            return entry;
        }
    }

    return NULL;
}

static asset_entry_t *cache_insert(mano_asset_cache_t *cache, const char *path,
                                   size_t path_size) {
    if (!cache_grow((void **)&cache->entries, &cache->entry_capacity,
                    cache->entry_count + 1U, sizeof(*cache->entries))) {
        return NULL;
    }

    char *copy = malloc(path_size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, path, path_size);
    copy[path_size] = '\0';

    asset_entry_t *entry = &cache->entries[cache->entry_count++];
    entry->path = copy;
    entry->texture = MANO_TEXTURE_NONE;
    entry->attempts = 0U;
    entry->queued = false;
    entry->retry_ticks = 0U;
    entry->serial = cache->serial_counter++;
    return entry;
}

static bool queued_matches(const asset_entry_t *entry, const asset_job_t *job) {
    return entry != NULL && entry->queued && entry->serial == job->serial;
}

static bool retryable(const asset_entry_t *entry) {
    if (entry->queued || entry->attempts >= MANO_ASSET_CACHE_MAX_ATTEMPTS) {
        return false;
    }

    return entry->attempts == 0U || SDL_GetTicks() >= entry->retry_ticks;
}

static void mark_failed(asset_entry_t *entry) {
    ++entry->attempts;

    entry->retry_ticks =
        SDL_GetTicks() + (uint64_t)MANO_ASSET_CACHE_RETRY_MS * entry->attempts;

    if (entry->attempts >= MANO_ASSET_CACHE_MAX_ATTEMPTS) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logImageLoadFailed",
                              entry->path);
    }
}

static void schedule_retry(mano_asset_cache_t *cache, const char *path,
                           size_t path_size) {
    for (size_t index = 0U; index < cache->retry_count; ++index) {
        if (strlen(cache->retry_paths[index]) == path_size &&
            memcmp(cache->retry_paths[index], path, path_size) == 0) {
            return;
        }
    }

    if (!cache_grow((void **)&cache->retry_paths, &cache->retry_capacity,
                    cache->retry_count + 1U, sizeof(*cache->retry_paths))) {
        return;
    }

    char *copy = malloc(path_size + 1U);

    if (copy == NULL) {
        return;
    }

    memcpy(copy, path, path_size);
    copy[path_size] = '\0';
    cache->retry_paths[cache->retry_count++] = copy;
}

// Discard runs on the polling thread, so the finished queue needs no separate
// lock: every job that finishes or is dropped at shutdown lands here exactly
// once.
static void job_discard(void *context) {
    asset_job_t *job = context;
    mano_asset_cache_t *cache = job->cache;

    if (!cache_grow((void **)&cache->done, &cache->done_capacity,
                    cache->done_count + 1U, sizeof(*cache->done))) {
        job_destroy(job);
        return;
    }

    cache->done[cache->done_count++] = job;
}

static void job_work(void *context) {
    asset_job_t *job = context;
    mano_image_t *image = NULL;
    const char *load_path = job->load_path != NULL ? job->load_path : job->path;

    if (mano_image_load(load_path, strlen(load_path), &image) == MANO_OK) {
        mano_image_premultiply_alpha(image);
        job->image = image;
        job->ok = true;
    }
}

static bool enqueue(mano_asset_cache_t *cache, const char *path,
                    size_t path_size, asset_entry_t *entry) {
    if (!cache_grow((void **)&cache->waiting, &cache->waiting_capacity,
                    cache->waiting_count + 1U, sizeof(*cache->waiting))) {
        return false;
    }

    asset_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    job->cache = cache;
    job->path = malloc(path_size + 1U);

    if (job->path == NULL) {
        free(job);
        return false;
    }

    memcpy(job->path, path, path_size);
    job->path[path_size] = '\0';
    job->load_path = resolve_load_path(cache, job->path, path_size);

    if (job->load_path == NULL) {
        job_destroy(job);
        return false;
    }

    job->serial = entry->serial;
    entry->queued = true;
    cache->waiting[cache->waiting_count++] = job;
    return true;
}

static void finish(mano_asset_cache_t *cache, asset_job_t *job) {
    asset_entry_t *entry = cache_find(cache, job->path, strlen(job->path));

    if (!queued_matches(entry, job)) {
        return;
    }

    entry->queued = false;
    ++entry->serial;

    mano_texture_id_t texture = MANO_TEXTURE_NONE;

    if (job->ok && job->image != NULL) {
        const mano_pixel_size_t extent = {
            .width = mano_image_width(job->image),
            .height = mano_image_height(job->image),
        };

        texture = mano_renderer_texture_create_rgba8(
            cache->gpu, mano_image_const_pixels(job->image), extent);
    }

    if (texture == MANO_TEXTURE_NONE) {
        mark_failed(entry);
        schedule_retry(cache, job->path, strlen(job->path));
        return;
    }

    if (entry->texture != MANO_TEXTURE_NONE) {
        mano_renderer_texture_destroy(cache->gpu, entry->texture);
    }

    entry->texture = texture;
    entry->attempts = MANO_ASSET_CACHE_MAX_ATTEMPTS;
}

mano_asset_cache_t *mano_asset_cache_create(mano_renderer_t *gpu,
                                            const char *root_dir,
                                            size_t root_dir_size) {
    if (gpu == NULL) {
        return NULL;
    }

    mano_asset_cache_t *cache = calloc(1U, sizeof(*cache));

    if (cache == NULL) {
        return NULL;
    }

    cache->gpu = gpu;

    if (root_dir != NULL && root_dir_size > 0U) {
        cache->root_dir = malloc(root_dir_size + 1U);

        if (cache->root_dir == NULL) {
            free(cache);
            return NULL;
        }

        memcpy(cache->root_dir, root_dir, root_dir_size);
        cache->root_dir[root_dir_size] = '\0';
        cache->root_dir_size = root_dir_size;
    }

    if (mano_task_pool_create(MANO_ASSET_CACHE_WORKER_COUNT, &cache->tasks) !=
        MANO_OK) {
        free(cache->root_dir);
        free(cache);
        return NULL;
    }

    cache->serial_counter = 1U;
    return cache;
}

void mano_asset_cache_destroy(mano_asset_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    // Join the workers before freeing jobs so discard still sees live memory.
    mano_task_pool_destroy(cache->tasks);
    mano_asset_cache_clear(cache);

    for (size_t index = 0U; index < cache->entry_count; ++index) {
        free(cache->entries[index].path);
    }

    for (size_t index = 0U; index < cache->retry_count; ++index) {
        free(cache->retry_paths[index]);
    }

    free(cache->entries);
    free(cache->waiting);
    free(cache->done);
    free(cache->retry_paths);
    free(cache->root_dir);
    free(cache);
}

mano_texture_id_t mano_asset_cache_texture(mano_asset_cache_t *cache,
                                           const char *path, size_t path_size) {
    if (cache == NULL || path == NULL || path_size == 0U) {
        return MANO_TEXTURE_NONE;
    }

    asset_entry_t *entry = cache_find(cache, path, path_size);

    if (entry == NULL) {
        entry = cache_insert(cache, path, path_size);

        if (entry == NULL) {
            return MANO_TEXTURE_NONE;
        }
    }

    if (retryable(entry) && !enqueue(cache, entry->path, path_size, entry)) {
        mark_failed(entry);
        schedule_retry(cache, entry->path, path_size);
    }

    return entry->texture;
}

void mano_asset_cache_prefetch(mano_asset_cache_t *cache, const char *path,
                               size_t path_size) {
    (void)mano_asset_cache_texture(cache, path, path_size);
}

void mano_asset_cache_pump(mano_asset_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    const uint64_t started = SDL_GetPerformanceCounter();
    const uint64_t frequency = SDL_GetPerformanceFrequency();

    for (uint32_t index = 0U; index < MANO_ASSET_CACHE_UPLOADS_PER_FRAME;
         ++index) {
        if (cache->in_flight == 0U || !mano_task_pool_poll(cache->tasks)) {
            break;
        }

        --cache->in_flight;

        if (cache->done_count == 0U) {
            continue;
        }

        asset_job_t *job = cache->done[--cache->done_count];
        finish(cache, job);
        job_destroy(job);

        if (frequency != 0U) {
            const uint64_t elapsed =
                (SDL_GetPerformanceCounter() - started) * 1000000U / frequency;

            if (elapsed >= MANO_ASSET_CACHE_UPLOAD_BUDGET_US) {
                break;
            }
        }
    }

    while (cache->waiting_count > 0U &&
           cache->in_flight < MANO_ASSET_CACHE_MAX_IN_FLIGHT) {
        asset_job_t *job = cache->waiting[--cache->waiting_count];
        asset_entry_t *entry = cache_find(cache, job->path, strlen(job->path));

        if (!queued_matches(entry, job)) {
            job_destroy(job);
            continue;
        }

        const mano_task_pool_job_t work = {job_work, job};
        const mano_task_pool_job_t discard = {job_discard, job};

        if (mano_task_pool_submit(cache->tasks, work, discard) == MANO_OK) {
            ++cache->in_flight;
            continue;
        }

        if (queued_matches(entry, job)) {
            entry->queued = false;
            mark_failed(entry);
            schedule_retry(cache, job->path, strlen(job->path));
        }

        job_destroy(job);
    }

    for (size_t index = 0U; index < cache->retry_count;) {
        char *path = cache->retry_paths[index];
        const size_t path_size = strlen(path);
        asset_entry_t *entry = cache_find(cache, path, path_size);

        if (entry != NULL && !entry->queued &&
            entry->attempts < MANO_ASSET_CACHE_MAX_ATTEMPTS) {
            if (SDL_GetTicks() < entry->retry_ticks) {
                ++index;
                continue;
            }

            if (!enqueue(cache, path, path_size, entry)) {
                mark_failed(entry);
                ++index;
                continue;
            }
        }

        free(path);
        cache->retry_paths[index] = cache->retry_paths[--cache->retry_count];
    }
}

uint32_t mano_asset_cache_pending(const mano_asset_cache_t *cache) {
    if (cache == NULL) {
        return 0U;
    }

    uint32_t queued = 0U;

    for (size_t index = 0U; index < cache->waiting_count; ++index) {
        const asset_job_t *job = cache->waiting[index];

        const asset_entry_t *entry =
            cache_find_const(cache, job->path, strlen(job->path));

        if (queued_matches(entry, job)) {
            ++queued;
        }
    }

    return cache->in_flight + queued;
}

bool mano_asset_cache_loaded(const mano_asset_cache_t *cache, const char *path,
                             size_t path_size) {
    if (cache == NULL || path == NULL) {
        return false;
    }

    const asset_entry_t *entry = cache_find_const(cache, path, path_size);
    return entry != NULL && entry->texture != MANO_TEXTURE_NONE;
}

bool mano_asset_cache_settled(const mano_asset_cache_t *cache, const char *path,
                              size_t path_size) {
    if (cache == NULL || path == NULL) {
        return true;
    }

    const asset_entry_t *entry = cache_find_const(cache, path, path_size);

    if (entry == NULL) {
        return true;
    }

    return entry->texture != MANO_TEXTURE_NONE ||
           (!entry->queued && entry->attempts >= MANO_ASSET_CACHE_MAX_ATTEMPTS);
}

void mano_asset_cache_invalidate(mano_asset_cache_t *cache, const char *path,
                                 size_t path_size) {
    if (cache == NULL || path == NULL) {
        return;
    }

    asset_entry_t *entry = cache_find(cache, path, path_size);

    if (entry == NULL) {
        return;
    }

    entry->attempts = 0U;
    entry->queued = false;
    entry->retry_ticks = 0U;
    ++entry->serial;
    schedule_retry(cache, entry->path, path_size);
}

void mano_asset_cache_drop(mano_asset_cache_t *cache, const char *path,
                           size_t path_size) {
    if (cache == NULL || path == NULL) {
        return;
    }

    for (size_t index = 0U; index < cache->entry_count; ++index) {
        asset_entry_t *entry = &cache->entries[index];

        if (strlen(entry->path) != path_size ||
            memcmp(entry->path, path, path_size) != 0) {
            continue;
        }

        if (entry->texture != MANO_TEXTURE_NONE) {
            mano_renderer_texture_destroy(cache->gpu, entry->texture);
        }

        free(entry->path);
        cache->entries[index] = cache->entries[--cache->entry_count];
        return;
    }
}

void mano_asset_cache_clear(mano_asset_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    for (size_t index = 0U; index < cache->entry_count; ++index) {
        asset_entry_t *entry = &cache->entries[index];

        if (entry->texture != MANO_TEXTURE_NONE) {
            mano_renderer_texture_destroy(cache->gpu, entry->texture);
        }

        free(entry->path);
    }

    cache->entry_count = 0U;

    for (size_t index = 0U; index < cache->waiting_count; ++index) {
        job_destroy(cache->waiting[index]);
    }

    cache->waiting_count = 0U;

    for (size_t index = 0U; index < cache->done_count; ++index) {
        job_destroy(cache->done[index]);
    }

    cache->done_count = 0U;

    for (size_t index = 0U; index < cache->retry_count; ++index) {
        free(cache->retry_paths[index]);
    }

    cache->retry_count = 0U;
}
