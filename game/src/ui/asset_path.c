#include "manotete/game/ui/asset_path.h"

#include "manotete/engine/core/hash.h"
#include "manotete/game/core/game.h"

uint64_t mano_asset_path_hash(const char *path, size_t size) {
    return mano_hash_fnv1a_bytes(path, size, MANO_HASH_FNV1A_OFFSET);
}

bool mano_is_absolute_asset_path(const char *path, size_t size) {
    if (path == NULL || size == 0) {
        return false;
    }

    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }

    return size >= 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
}

mano_text_result_t mano_asset_path_resolve(const mano_game_t *game,
                                           const char *relative,
                                           size_t relative_size) {
    (void)relative_size;
    return mano_game_absolute_path(game, relative);
}
