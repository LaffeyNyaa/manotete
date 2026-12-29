#include "manotete/game/recording/asset_index.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/resource_store.h"
#include "manotete/game/recording/recording_text.h"

typedef struct mano_asset_index_pair {
    char *path;
    char *rel;
} mano_asset_index_pair_t;

struct mano_asset_index {
    mano_asset_index_pair_t *items;
    size_t count;
    size_t capacity;
};

static bool asset_index_push(mano_asset_index_t *index, const char *path,
                             const char *rel) {
    if (path == NULL || rel == NULL || rel[0] == '\0') {
        return true;
    }

    for (size_t i = 0U; i < index->count; ++i) {
        if (strcmp(index->items[i].path, path) == 0) {
            return true;
        }
    }

    if (index->count == index->capacity) {
        size_t next = index->capacity == 0U ? 16U : index->capacity * 2U;

        mano_asset_index_pair_t *items =
            realloc(index->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        index->items = items;
        index->capacity = next;
    }

    mano_text_result_t path_copy = mano_recording_text_copy(path, strlen(path));
    mano_text_result_t rel_copy = mano_recording_text_copy(rel, strlen(rel));

    if (path_copy.status != MANO_OK || rel_copy.status != MANO_OK) {
        free(path_copy.text);
        free(rel_copy.text);
        return false;
    }

    index->items[index->count].path = path_copy.text;
    index->items[index->count].rel = rel_copy.text;
    ++index->count;
    return true;
}

mano_asset_index_t *
mano_asset_index_create(const mano_session_context_t *context) {
    if (context == NULL) {
        return NULL;
    }

    mano_asset_index_t *index = calloc(1U, sizeof(*index));

    if (index == NULL) {
        return NULL;
    }

    const mano_resource_store_t *resources = context->resources;

    if (resources != NULL) {
        const mano_resource_entry_list_t *entries =
            mano_resource_store_entries(resources);

        if (entries != NULL) {
            for (size_t i = 0U; i < entries->count; ++i) {
                const mano_resource_entry_t *entry = &entries->items[i];

                if (entry->available && entry->rel[0] != '\0') {
                    if (!asset_index_push(index, entry->path, entry->rel)) {
                        mano_asset_index_destroy(index);
                        return NULL;
                    }
                }
            }
        }
    }

    for (size_t i = 0U; i < context->owned.count; ++i) {
        const mano_owned_resource_t *owned = &context->owned.items[i];

        if (owned->rel != NULL && owned->rel[0] != '\0' &&
            !asset_index_push(index, owned->path, owned->rel)) {
            mano_asset_index_destroy(index);
            return NULL;
        }
    }

    return index;
}

void mano_asset_index_destroy(mano_asset_index_t *index) {
    if (index == NULL) {
        return;
    }

    for (size_t i = 0U; i < index->count; ++i) {
        free(index->items[i].path);
        free(index->items[i].rel);
    }

    free(index->items);
    free(index);
}

const char *mano_asset_index_find(const mano_asset_index_t *index,
                                  const char *path, size_t path_size) {
    if (index == NULL || path == NULL || path_size == 0U) {
        return NULL;
    }

    for (size_t i = 0U; i < index->count; ++i) {
        if (strlen(index->items[i].path) == path_size &&
            memcmp(index->items[i].path, path, path_size) == 0) {
            return index->items[i].rel;
        }
    }

    return NULL;
}
