#include "manotete/game/net/bot_publish_hasher.h"

#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"

void mano_bot_publish_hash(mano_bot_publish_file_list_t *files) {
    if (files == NULL) {
        return;
    }

    bool root_ok = true;

    for (size_t index = 0U; index < files->count; ++index) {
        mano_bot_publish_file_t *file = &files->items[index];

        if (!root_ok) {
            file->ok = false;
            continue;
        }

        file->ok = false;

        // Only files that exist and fit the offer bound may be hashed; the
        // character.json root gates the rest of the batch.
        uint64_t size = 0U;

        if (mano_file_io_size(file->path, strlen(file->path), &size) ==
                MANO_OK &&
            size != 0U && size <= MANO_MAX_OFFER_BYTES) {
            mano_sha256_digest_t digest;

            if (mano_sha256_hash_file(file->path, &digest) == MANO_OK) {
                memcpy(file->digest, digest.bytes, MANO_HASH_SIZE);
                file->size = (uint32_t)size;
                file->ok = true;
            }
        }

        if (file->kind == MANO_RESOURCE_CHARACTER_JSON && !file->ok) {
            root_ok = false;
        }
    }
}
