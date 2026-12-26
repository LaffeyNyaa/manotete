#ifndef MANOTETE_ENGINE_CORE_DIGEST_MEMO_TYPES_H
#define MANOTETE_ENGINE_CORE_DIGEST_MEMO_TYPES_H

#include <cstdint>

#include "manotete/engine/core/sha256.h"

namespace manotete::engine::core {
struct digest_memo_entry {
    std::uint64_t size = 0;
    std::int64_t modified = 0;
    sha256_digest digest{};
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_DIGEST_MEMO_TYPES_H
