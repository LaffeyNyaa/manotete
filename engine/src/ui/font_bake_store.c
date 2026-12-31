#include "manotete/engine/ui/font_bake_store.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_bake_codec.h"
#include "manotete/engine/ui/text_rasterizer.h"

static const uint64_t BAKE_MAX_FILE_BYTES = 32ULL * 1024ULL * 1024ULL;
static const size_t BAKE_KEEP_PREVIOUS = 2U;
static const char BAKE_FILE_PATTERN[] = "fontbake-*.bin";
static const char BAKE_DIRECTORY[] = "cache/fonts";

// The four values one bake save carries; heap-allocated so the worker owns
// every byte it reads and the cache can release its own entries immediately.
typedef struct mano_bake_save_job {
    mano_baked_glyph_table_t entries;
    char *path;
    char *directory;
    uint64_t fingerprint;
} mano_bake_save_job_t;

typedef struct mano_stale_file {
    char *name;
    int64_t modified;
} mano_stale_file_t;

typedef struct mano_stale_scan {
    const char *directory;
    const char *keep_tail;
    mano_stale_file_t *items;
    size_t count;
    size_t capacity;
} mano_stale_scan_t;

static char *copy_text(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return NULL;
    }

    return mano_text_duplicate(text, strlen(text));
}

static void release_job(mano_bake_save_job_t *job) {
    mano_baked_glyph_table_release(&job->entries);
    free(job->path);
    free(job->directory);
    free(job);
}

static void run_bake_save(void *context) {
    mano_bake_save_job_t *job = (mano_bake_save_job_t *)context;

    const mano_bytes_result_t encoded =
        mano_font_bake_encode(job->fingerprint, &job->entries);

    if (encoded.status == MANO_OK && encoded.data != NULL &&
        job->path != NULL) {
        const mano_text_result_t staged =
            mano_file_temp_path(job->path, strlen(job->path));

        if (staged.status == MANO_OK && staged.text != NULL) {
            const size_t staged_size = strlen(staged.text);
            const mano_status_t written = mano_file_io_write(
                staged.text, staged_size, encoded.data, encoded.size);
            bool renamed = false;

            if (written == MANO_OK) {
                const mano_file_path_pair_t pair = {
                    .source = staged.text,
                    .source_size = staged_size,
                    .destination = job->path,
                    .destination_size = strlen(job->path),
                };

                renamed = mano_file_io_rename(&pair) == MANO_OK;
            }

            if (!renamed) {
                (void)mano_file_io_remove_quiet(staged.text, staged_size);
            } else if (job->directory != NULL) {
                mano_font_bake_store_prune(job->directory, job->path);
            }

            free(staged.text);
        }
    }

    free(encoded.data);
    release_job(job);
}

static bool visit_stale(const char *name, size_t name_size, bool is_directory,
                        void *user) {
    (void)is_directory;
    mano_stale_scan_t *scan = (mano_stale_scan_t *)user;

    if (name_size == strlen(scan->keep_tail) &&
        memcmp(name, scan->keep_tail, name_size) == 0) {
        return true;
    }

    if (scan->count >= scan->capacity) {
        const size_t grown = scan->capacity == 0U ? 16U : scan->capacity * 2U;

        mano_stale_file_t *items = (mano_stale_file_t *)realloc(
            scan->items, grown * sizeof(mano_stale_file_t));

        if (items == NULL) {
            return false;
        }

        scan->items = items;
        scan->capacity = grown;
    }

    const mano_text_result_t path = mano_file_join(
        scan->directory, strlen(scan->directory), name, name_size);

    int64_t modified = 0;

    if (path.status == MANO_OK && path.text != NULL) {
        (void)mano_file_io_modified(path.text, strlen(path.text), &modified);
        free(path.text);
    }

    char *stored = (char *)malloc(name_size + 1U);

    if (stored == NULL) {
        return false;
    }

    memcpy(stored, name, name_size);
    stored[name_size] = '\0';

    scan->items[scan->count].name = stored;
    scan->items[scan->count].modified = modified;
    scan->count += 1U;

    return true;
}

static int compare_stale_newest_first(const void *left, const void *right) {
    const mano_stale_file_t *a = (const mano_stale_file_t *)left;
    const mano_stale_file_t *b = (const mano_stale_file_t *)right;
    return a->modified > b->modified ? -1 : (a->modified < b->modified ? 1 : 0);
}

mano_text_result_t mano_font_bake_store_file_name(uint64_t fingerprint) {
    static const char HEX[] = "0123456789abcdef";
    char name[40];
    size_t at = 0U;

    memcpy(name + at, "fontbake-", 9U);
    at += 9U;

    for (int shift = 60; shift >= 0; shift -= 4) {
        name[at++] = HEX[(fingerprint >> shift) & 0xFU];
    }

    memcpy(name + at, ".bin", 5U);
    at += 4U;

    char *copy = (char *)malloc(at + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(copy, name, at + 1U);
    return (mano_text_result_t){MANO_OK, copy};
}

const char *mano_font_bake_store_file_tail(const char *path) {
    if (path == NULL) {
        return "";
    }

    const char *tail = path;

    for (const char *at = path; *at != '\0'; ++at) {
        if (*at == '/' || *at == '\\') {
            tail = at + 1;
        }
    }

    return tail;
}

mano_status_t mano_font_bake_store_read_entries(const char *path,
                                                uint64_t fingerprint,
                                                mano_baked_glyph_table_t *out) {
    if (path == NULL || path[0] == '\0') {
        return MANO_ERR_NOT_FOUND;
    }

    const size_t path_size = strlen(path);
    uint64_t size = 0U;

    if (mano_file_io_size(path, path_size, &size) != MANO_OK) {
        return MANO_ERR_NOT_FOUND;
    }

    if (size == 0U || size > BAKE_MAX_FILE_BYTES) {
        (void)mano_file_io_remove_quiet(path, path_size);
        return MANO_ERR_PARSE;
    }

    const mano_bytes_result_t bytes = mano_file_io_read(path, path_size);

    if (bytes.status != MANO_OK || bytes.data == NULL) {
        return MANO_ERR_IO;
    }

    const mano_status_t status =
        mano_font_bake_decode(fingerprint, bytes.data, bytes.size, out);

    free(bytes.data);

    if (status == MANO_ERR_PARSE) {
        (void)mano_file_io_remove_quiet(path, path_size);
    }

    return status;
}

void mano_font_bake_store_prune(const char *directory, const char *keep) {
    if (directory == NULL || directory[0] == '\0') {
        return;
    }

    mano_stale_scan_t scan = {
        .directory = directory,
        .keep_tail = keep != NULL ? mano_font_bake_store_file_tail(keep) : "",
    };

    (void)mano_file_io_entries(directory, strlen(directory), BAKE_FILE_PATTERN,
                               sizeof(BAKE_FILE_PATTERN) - 1U,
                               MANO_FILE_ENTRY_FILTER_FILES, visit_stale,
                               &scan);

    if (scan.count > 1U) {
        qsort(scan.items, scan.count, sizeof(mano_stale_file_t),
              compare_stale_newest_first);
    }

    for (size_t index = BAKE_KEEP_PREVIOUS; index < scan.count; ++index) {
        const mano_text_result_t path =
            mano_file_join(directory, strlen(directory), scan.items[index].name,
                           strlen(scan.items[index].name));

        if (path.status == MANO_OK && path.text != NULL) {
            (void)mano_file_io_remove_quiet(path.text, strlen(path.text));
            free(path.text);
        }
    }

    for (size_t index = 0U; index < scan.count; ++index) {
        free(scan.items[index].name);
    }

    free(scan.items);
}

void mano_font_bake_store_save(mano_font_bake_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    const char *directory = mano_font_bake_cache_directory(cache);
    const char *path = mano_font_bake_cache_path(cache);
    mano_baked_glyph_table_t *entries = mano_font_bake_cache_entries(cache);
    mano_background_task_set_t *saver = mano_font_bake_cache_saver(cache);

    if (directory[0] == '\0' || path[0] == '\0' || entries == NULL ||
        entries->count == 0U || saver == NULL) {
        return;
    }

    mano_bake_save_job_t *job =
        (mano_bake_save_job_t *)calloc(1U, sizeof(mano_bake_save_job_t));

    if (job == NULL) {
        return;
    }

    job->entries = *entries;
    mano_baked_glyph_table_init(entries);
    job->directory = copy_text(directory);
    job->path = copy_text(path);
    job->fingerprint = mano_font_bake_cache_fingerprint_value(cache);

    if (job->directory == NULL || job->path == NULL) {
        release_job(job);
        return;
    }

    const mano_background_task_t task = {run_bake_save, job};

    if (mano_background_task_set_start(saver, task) != MANO_OK) {
        release_job(job);
    }
}

mano_font_bake_cache_t *
mano_font_bake_store_create_cache(const mano_font_set_t *fonts) {
    const mano_text_result_t user = mano_paths_pref_directory();

    const uint64_t fingerprint =
        mano_font_bake_fingerprint(fonts, MANO_PROJECT_VERSION);

    const mano_text_result_t name = mano_font_bake_store_file_name(fingerprint);

    if (user.status != MANO_OK || name.status != MANO_OK) {
        free(user.text);
        free(name.text);
        return NULL;
    }

    mano_font_bake_cache_t *cache = mano_font_bake_cache_create_empty();

    if (cache == NULL) {
        free(user.text);
        free(name.text);
        return NULL;
    }

    char *path = NULL;

    if (user.text != NULL && user.text[0] != '\0') {
        const mano_text_result_t directory =
            mano_file_join(user.text, strlen(user.text), BAKE_DIRECTORY,
                           sizeof(BAKE_DIRECTORY) - 1U);

        if (directory.status == MANO_OK && directory.text != NULL) {
            (void)mano_file_io_make_dir(directory.text, strlen(directory.text));

            const mano_text_result_t joined =
                mano_file_join(directory.text, strlen(directory.text),
                               name.text, strlen(name.text));

            if (joined.status == MANO_OK && joined.text != NULL) {
                mano_font_bake_cache_set_paths(cache, directory.text,
                                               joined.text);

                path = joined.text;
            }

            free(directory.text);
        }
    }

    free(user.text);
    free(name.text);

    mano_font_bake_cache_set_fingerprint(cache, fingerprint);

    const bool hit =
        path != NULL &&
        mano_font_bake_store_read_entries(
            path, fingerprint, mano_font_bake_cache_entries(cache)) == MANO_OK;

    mano_font_bake_cache_set_disk_hit(cache, hit);
    free(path);

    return cache;
}
