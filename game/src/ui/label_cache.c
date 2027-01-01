#include "manotete/game/ui/label_cache.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/ui/ui_text.h"

struct mano_label_cache {
    uint64_t key;
    bool valid;
    char *text;
};

uint64_t mano_label_key_seed(void) { return MANO_HASH_FNV1A_OFFSET; }

uint64_t mano_label_key_value(uint64_t key, uint64_t value) {
    return mano_hash_fnv1a_bytes(&value, sizeof(value), key);
}

uint64_t mano_label_key_text(uint64_t key, const char *text, size_t size) {
    return mano_hash_fnv1a_bytes(text, size, key);
}

mano_label_cache_t *mano_label_cache_create(void) {
    return calloc(1, sizeof(mano_label_cache_t));
}

void mano_label_cache_destroy(mano_label_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    free(cache->text);
    free(cache);
}

bool mano_label_cache_matches(const mano_label_cache_t *cache, uint64_t key) {
    return cache != NULL && cache->valid && cache->key == key;
}

const char *mano_label_cache_text(const mano_label_cache_t *cache) {
    return cache != NULL ? cache->text : NULL;
}

mano_status_t mano_label_cache_store(mano_label_cache_t *cache, uint64_t key,
                                     const char *text, size_t size) {
    if (cache == NULL || (text == NULL && size > 0)) {
        return MANO_ERR_INVALID;
    }

    if (mano_ui_text_replace(&cache->text, text, size) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    cache->key = key;
    cache->valid = true;
    return MANO_OK;
}
