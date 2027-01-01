#include "manotete/game/ui/version_badge.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/ui/label_cache.h"

struct mano_version_badge {
    mano_label_cache_t *cache;
};

mano_version_badge_t *mano_version_badge_create(void) {
    mano_version_badge_t *badge = calloc(1, sizeof(*badge));

    if (badge == NULL) {
        return NULL;
    }

    badge->cache = mano_label_cache_create();

    if (badge->cache == NULL) {
        free(badge);
        return NULL;
    }

    return badge;
}

void mano_version_badge_destroy(mano_version_badge_t *badge) {
    if (badge == NULL) {
        return;
    }

    mano_label_cache_destroy(badge->cache);
    free(badge);
}

mano_version_badge_t *mano_version_badge_instance(void) {
    static mano_version_badge_t *badge = NULL;

    if (badge == NULL) {
        badge = mano_version_badge_create();
    }

    return badge;
}

const char *mano_version_badge_text(mano_version_badge_t *badge,
                                    const char *version, size_t version_size) {
    if (badge == NULL || version == NULL) {
        return NULL;
    }

    const uint64_t key =
        mano_label_key_text(mano_label_key_seed(), version, version_size);

    if (!mano_label_cache_matches(badge->cache, key)) {
        char *label = malloc(version_size + 2U);

        if (label == NULL) {
            return NULL;
        }

        label[0] = 'V';
        memcpy(label + 1, version, version_size);
        label[version_size + 1U] = '\0';

        const mano_status_t status =
            mano_label_cache_store(badge->cache, key, label, version_size + 1U);

        free(label);

        if (status != MANO_OK) {
            return NULL;
        }
    }

    return mano_label_cache_text(badge->cache);
}
