#include "manotete/engine/ui/font_bake_cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/ui/font_bake_store.h"
#include "manotete/engine/ui/text_rasterizer.h"

struct mano_font_bake_cache {
    mano_baked_glyph_table_t entries;
    uint64_t *wanted;
    size_t wanted_count;
    size_t wanted_capacity;
    char *directory;
    char *path;
    uint64_t fingerprint;
    bool disk_hit;
    bool ready;
    bool dirty;
    bool finalized;
    mano_background_task_set_t *saver;
};

static char *copy_text(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return NULL;
    }

    const size_t size = strlen(text);
    char *copy = (char *)malloc(size + 1U);

    if (copy != NULL) {
        memcpy(copy, text, size + 1U);
    }

    return copy;
}

static size_t wanted_lower_bound(const mano_font_bake_cache_t *cache,
                                 uint64_t key) {
    size_t low = 0U;
    size_t high = cache->wanted_count;

    while (low < high) {
        const size_t middle = low + ((high - low) / 2U);

        if (cache->wanted[middle] < key) {
            low = middle + 1U;
        } else {
            high = middle;
        }
    }

    return low;
}

mano_font_bake_cache_t *
mano_font_bake_cache_create(const mano_font_set_t *fonts) {
    return mano_font_bake_store_create_cache(fonts);
}

mano_font_bake_cache_t *mano_font_bake_cache_create_empty(void) {
    mano_font_bake_cache_t *cache =
        (mano_font_bake_cache_t *)calloc(1U, sizeof(mano_font_bake_cache_t));

    if (cache == NULL) {
        return NULL;
    }

    mano_baked_glyph_table_init(&cache->entries);

    if (mano_background_task_set_create(&cache->saver) != MANO_OK) {
        mano_font_bake_cache_destroy(cache);
        return NULL;
    }

    return cache;
}

void mano_font_bake_cache_destroy(mano_font_bake_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    mano_background_task_set_destroy(cache->saver);
    mano_baked_glyph_table_release(&cache->entries);
    free(cache->wanted);
    free(cache->directory);
    free(cache->path);
    free(cache);
}

mano_baked_glyph_table_t *
mano_font_bake_cache_entries(mano_font_bake_cache_t *cache) {
    return cache == NULL ? NULL : &cache->entries;
}

bool mano_font_bake_cache_wants(const mano_font_bake_cache_t *cache,
                                uint64_t key) {
    if (cache == NULL) {
        return false;
    }

    const size_t at = wanted_lower_bound(cache, key);

    return at < cache->wanted_count && cache->wanted[at] == key;
}

bool mano_font_bake_cache_mark_wanted(mano_font_bake_cache_t *cache,
                                      uint64_t key) {
    if (cache == NULL) {
        return false;
    }

    const size_t at = wanted_lower_bound(cache, key);

    if (at < cache->wanted_count && cache->wanted[at] == key) {
        return false;
    }

    if (cache->wanted_count >= cache->wanted_capacity) {
        const size_t grown =
            cache->wanted_capacity == 0U ? 64U : cache->wanted_capacity * 2U;

        uint64_t *block =
            (uint64_t *)realloc(cache->wanted, grown * sizeof(uint64_t));

        if (block == NULL) {
            return false;
        }

        cache->wanted = block;
        cache->wanted_capacity = grown;
    }

    if (at < cache->wanted_count) {
        memmove(cache->wanted + at + 1U, cache->wanted + at,
                (cache->wanted_count - at) * sizeof(uint64_t));
    }

    cache->wanted[at] = key;
    cache->wanted_count += 1U;

    return true;
}

void mano_font_bake_cache_clear_wanted(mano_font_bake_cache_t *cache) {
    if (cache != NULL) {
        cache->wanted_count = 0U;
    }
}

void mano_font_bake_cache_clear_entries(mano_font_bake_cache_t *cache) {
    if (cache != NULL) {
        mano_baked_glyph_table_clear(&cache->entries);
    }
}

const char *
mano_font_bake_cache_directory(const mano_font_bake_cache_t *cache) {
    return cache == NULL ? ""
                         : (cache->directory != NULL ? cache->directory : "");
}

const char *mano_font_bake_cache_path(const mano_font_bake_cache_t *cache) {
    return cache == NULL ? "" : (cache->path != NULL ? cache->path : "");
}

uint64_t
mano_font_bake_cache_fingerprint_value(const mano_font_bake_cache_t *cache) {
    return cache == NULL ? 0U : cache->fingerprint;
}

bool mano_font_bake_cache_disk_hit(const mano_font_bake_cache_t *cache) {
    return cache != NULL && cache->disk_hit;
}

bool mano_font_bake_cache_ready(const mano_font_bake_cache_t *cache) {
    return cache != NULL && cache->ready;
}

void mano_font_bake_cache_set_ready(mano_font_bake_cache_t *cache, bool value) {
    if (cache != NULL) {
        cache->ready = value;
    }
}

bool mano_font_bake_cache_dirty(const mano_font_bake_cache_t *cache) {
    return cache != NULL && cache->dirty;
}

void mano_font_bake_cache_set_dirty(mano_font_bake_cache_t *cache, bool value) {
    if (cache != NULL) {
        cache->dirty = value;
    }
}

bool mano_font_bake_cache_finalized(const mano_font_bake_cache_t *cache) {
    return cache != NULL && cache->finalized;
}

void mano_font_bake_cache_set_finalized(mano_font_bake_cache_t *cache,
                                        bool value) {
    if (cache != NULL) {
        cache->finalized = value;
    }
}

void mano_font_bake_cache_save(mano_font_bake_cache_t *cache) {
    mano_font_bake_store_save(cache);
}

void mano_font_bake_cache_set_paths(mano_font_bake_cache_t *cache,
                                    const char *directory, const char *path) {
    if (cache == NULL) {
        return;
    }

    free(cache->directory);
    free(cache->path);
    cache->directory = copy_text(directory);
    cache->path = copy_text(path);
}

void mano_font_bake_cache_set_fingerprint(mano_font_bake_cache_t *cache,
                                          uint64_t fingerprint) {
    if (cache != NULL) {
        cache->fingerprint = fingerprint;
    }
}

void mano_font_bake_cache_set_disk_hit(mano_font_bake_cache_t *cache,
                                       bool value) {
    if (cache != NULL) {
        cache->disk_hit = value;
    }
}

mano_background_task_set_t *
mano_font_bake_cache_saver(mano_font_bake_cache_t *cache) {
    return cache == NULL ? NULL : cache->saver;
}
