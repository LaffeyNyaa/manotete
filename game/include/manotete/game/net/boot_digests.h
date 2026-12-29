#ifndef MANO_GAME_NET_BOOT_DIGESTS_H
#define MANO_GAME_NET_BOOT_DIGESTS_H

#include <stddef.h>

#include "manotete/engine/core/sha256_digest_types.h"
#include "manotete/game/net/boot_digests_types.h"

/// @param digests Borrowed boot digest index; must not be NULL.
/// @param path Borrowed path to look up.
/// @param path_size Byte count of `path`.
/// @return The recorded digest for `path`, or NULL when no boot slot carries
/// it.
const mano_sha256_digest_t *
mano_boot_digests_find(const mano_boot_digests_t *digests, const char *path,
                       size_t path_size);

/// Releases every path owned by `digests` and empties it.
void mano_boot_digests_destroy(mano_boot_digests_t *digests);

#endif // MANO_GAME_NET_BOOT_DIGESTS_H
