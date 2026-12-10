#include "manotete/game/text/utf8.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "manotete/engine/core/utf8.h"

namespace manotete::game::text {

std::size_t utf8_prefix_length(std::string_view text, std::size_t room) {
    const std::size_t limit = std::min(room, text.size());

    if (limit == text.size()) {
        return limit;
    }

    return engine::core::utf8_previous(text, limit + 1);
}

} // namespace manotete::game::text
