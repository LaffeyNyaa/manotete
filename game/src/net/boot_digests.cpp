#include "manotete/game/net/boot_digests.h"

#include <string>
#include <unordered_map>

#include "manotete/engine/core/sha256.h"

namespace manotete::game::net {
const engine::core::sha256_digest *
boot_digests::find(const std::string &path) const {
    const auto entry = by_path.find(path);
    return entry != by_path.end() ? &entry->second : nullptr;
}
} // namespace manotete::game::net
