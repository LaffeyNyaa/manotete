#pragma once

#include <string>
#include <unordered_map>

#include "mano/engine/core/sha256.h"

namespace mano::game::net {

/** The digest a boot-time hashing job produced for one file. */
struct boot_hash_slot {
    std::string path;
    bool ok = false;
    engine::core::sha256_digest digest{};
};

/** Digests of the room's preview files, keyed by absolute path. */
struct boot_digests {
    std::unordered_map<std::string, engine::core::sha256_digest> by_path;

    /** The digest of `path`, or nullptr when it has none. */
    const engine::core::sha256_digest *find(const std::string &path) const {
        const auto entry = by_path.find(path);

        return entry != by_path.end() ? &entry->second : nullptr;
    }
};

} // namespace mano::game::net
