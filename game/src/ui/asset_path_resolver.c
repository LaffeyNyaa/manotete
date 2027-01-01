#include "manotete/game/ui/asset_path_resolver.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/asset_path.h"

#define MANO_ASSET_PATH_RESOLVER_DEFAULT_LIMIT 4096U

typedef struct mano_asset_path_entry {
    uint64_t hash;
    char *relative;
    char *absolute;
} mano_asset_path_entry_t;

struct mano_asset_path_resolver {
    size_t memo_limit;
    char *root;
    mano_asset_path_entry_t *entries;
    size_t count;
    size_t capacity;
};

static void
mano_asset_path_resolver_clear(mano_asset_path_resolver_t *resolver) {
    for (size_t i = 0; i < resolver->count; ++i) {
        free(resolver->entries[i].relative);
        free(resolver->entries[i].absolute);
    }

    resolver->count = 0;
}

mano_asset_path_resolver_t *mano_asset_path_resolver_create(size_t memo_limit) {
    mano_asset_path_resolver_t *resolver = calloc(1, sizeof(*resolver));

    if (resolver == NULL) {
        return NULL;
    }

    resolver->memo_limit =
        memo_limit > 0 ? memo_limit : MANO_ASSET_PATH_RESOLVER_DEFAULT_LIMIT;

    return resolver;
}

void mano_asset_path_resolver_destroy(mano_asset_path_resolver_t *resolver) {
    if (resolver == NULL) {
        return;
    }

    mano_asset_path_resolver_clear(resolver);
    free(resolver->entries);
    free(resolver->root);
    free(resolver);
}

const char *
mano_asset_path_resolver_resolve(mano_asset_path_resolver_t *resolver,
                                 const mano_game_t *game, const char *relative,
                                 size_t relative_size) {
    if (resolver == NULL || game == NULL || relative == NULL) {
        return NULL;
    }

    const char *directory =
        mano_store_user_dir(mano_game_data((mano_game_t *)game));

    const size_t directory_size = directory != NULL ? strlen(directory) : 0U;

    if (directory_size !=
            (resolver->root != NULL ? strlen(resolver->root) : 0U) ||
        (directory_size > 0 &&
         (resolver->root == NULL ||
          memcmp(directory, resolver->root, directory_size) != 0))) {
        mano_asset_path_resolver_clear(resolver);
        free(resolver->root);
        resolver->root = NULL;

        if (directory_size > 0) {
            resolver->root = malloc(directory_size + 1U);

            if (resolver->root == NULL) {
                return NULL;
            }

            memcpy(resolver->root, directory, directory_size + 1U);
        }
    }

    const uint64_t hash = mano_asset_path_hash(relative, relative_size);

    for (size_t i = 0; i < resolver->count; ++i) {
        if (resolver->entries[i].hash == hash &&
            resolver->entries[i].relative != NULL &&
            strlen(resolver->entries[i].relative) == relative_size &&
            memcmp(resolver->entries[i].relative, relative, relative_size) ==
                0) {
            return resolver->entries[i].absolute;
        }
    }

    if (resolver->count >= resolver->memo_limit) {
        mano_asset_path_resolver_clear(resolver);
    }

    char *key = malloc(relative_size + 1U);

    if (key == NULL) {
        return NULL;
    }

    memcpy(key, relative, relative_size);
    key[relative_size] = '\0';

    const mano_text_result_t joined =
        mano_asset_path_resolve(game, key, relative_size);

    if (joined.status != MANO_OK || joined.text == NULL) {
        free(joined.text);
        return NULL;
    }

    if (resolver->count == resolver->capacity) {
        const size_t next =
            resolver->capacity > 0 ? resolver->capacity * 2U : 32U;

        mano_asset_path_entry_t *grown =
            realloc(resolver->entries, next * sizeof(*grown));

        if (grown == NULL) {
            free(key);
            free(joined.text);
            return NULL;
        }

        resolver->entries = grown;
        resolver->capacity = next;
    }

    mano_asset_path_entry_t *entry = &resolver->entries[resolver->count++];
    entry->hash = hash;
    entry->relative = key;
    entry->absolute = joined.text;
    return entry->absolute;
}
