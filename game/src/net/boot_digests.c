#include "manotete/game/net/boot_digests.h"

#include <stdlib.h>
#include <string.h>

const mano_sha256_digest_t *
mano_boot_digests_find(const mano_boot_digests_t *digests, const char *path,
                       size_t path_size) {
    if (digests == NULL || path == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < digests->count; ++index) {
        const mano_boot_hash_slot_t *slot = &digests->items[index];

        if (slot->ok && slot->path != NULL && strlen(slot->path) == path_size &&
            memcmp(slot->path, path, path_size) == 0) {
            return &slot->digest;
        }
    }

    return NULL;
}

void mano_boot_digests_destroy(mano_boot_digests_t *digests) {
    if (digests == NULL) {
        return;
    }

    for (size_t index = 0U; index < digests->count; ++index) {
        free(digests->items[index].path);
    }

    free(digests->items);
    digests->items = NULL;
    digests->count = 0U;
    digests->capacity = 0U;
}
