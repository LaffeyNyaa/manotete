#ifndef MANOTETE_GAME_NET_BOOT_DIGESTS_H
#define MANOTETE_GAME_NET_BOOT_DIGESTS_H

#include <string>
#include <unordered_map>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::net {
struct boot_hash_slot {
    std::string path;
    bool ok = false;
    engine::core::sha256_digest digest{};
};

struct boot_digests {
    std::unordered_map<std::string, engine::core::sha256_digest> by_path;

    /// @param path Borrowed path to look up.
    /// @return The digest recorded for `path`, or null when no boot slot
    /// carries it.
    [[nodiscard]] const engine::core::sha256_digest *
    find(const std::string &path) const;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOOT_DIGESTS_H
