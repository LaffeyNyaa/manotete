#pragma once

#include <string>
#include <unordered_map>

#include "mano/engine/core/sha256.h"

namespace mano::game::net {

struct boot_hash_slot {
    std::string path;
    bool ok = false;
    engine::core::sha256_digest digest{};
};

struct boot_digests {
    std::unordered_map<std::string, engine::core::sha256_digest> by_path;

    const engine::core::sha256_digest *find(const std::string &path) const {
        const auto entry = by_path.find(path);

        return entry != by_path.end() ? &entry->second : nullptr;
    }
};

} // namespace mano::game::net
