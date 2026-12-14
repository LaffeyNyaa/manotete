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

    [[nodiscard]] const engine::core::sha256_digest *
    find(const std::string &path) const {
        const auto entry = by_path.find(path);
        return entry != by_path.end() ? &entry->second : nullptr;
    }
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOOT_DIGESTS_H
