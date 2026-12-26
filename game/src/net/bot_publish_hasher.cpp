#include "manotete/game/net/bot_publish_hasher.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <vector>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/server_types.h"

namespace manotete::game::net::detail {
void bot_publish_hasher::hash(std::vector<bot_publish_file> &files) {
    bool root_ok = true;

    for (bot_publish_file &file : files) {
        if (!root_ok) {
            break;
        }

        try {
            const std::optional<std::size_t> size =
                engine::platform::file::file_io::size(file.path);

            if (size && *size != 0 &&
                static_cast<std::uint64_t>(*size) <= max_offer_bytes) {
                const engine::core::sha256_digest digest =
                    engine::core::sha256::sha256_file(file.path);

                std::ranges::copy(digest, file.digest.begin());

                file.size = static_cast<std::uint32_t>(*size);
                file.ok = true;
            }
        } catch (const std::exception &) {
            file.ok = false;
        }

        if (file.kind == resource_kind::CharacterJson && !file.ok) {
            root_ok = false;
        }
    }
}
} // namespace manotete::game::net::detail
