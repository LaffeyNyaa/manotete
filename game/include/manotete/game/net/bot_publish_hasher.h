#ifndef MANOTETE_GAME_NET_BOT_PUBLISH_HASHER_H
#define MANOTETE_GAME_NET_BOT_PUBLISH_HASHER_H

#include <vector>

#include "manotete/game/net/server_types.h"

namespace manotete::game::net::detail {
/// Hashes the files of one bot-published character on a worker, so the server
/// thread never reads a file itself. `character.json` gates the rest: once it
/// is missing, unreadable or over the offer limit the remaining files are left
/// unhashed, because a batch without its root entry can never be admitted.
class bot_publish_hasher {
  public:
    /// Fills each file's digest, size and `ok` flag in batch order.
    /// @param files Mutable file list of one batch to hash in place.
    static void hash(std::vector<bot_publish_file> &files);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_PUBLISH_HASHER_H
