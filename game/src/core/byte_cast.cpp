#include "manotete/game/core/byte_cast.h"

#include <bit>
#include <cstdint>

namespace manotete::game::core {
const char *byte_cast::as_chars(const void *data) {
    return std::bit_cast<const char *>(std::bit_cast<std::uintptr_t>(data));
}

char *byte_cast::as_chars(void *data) {
    return std::bit_cast<char *>(std::bit_cast<std::uintptr_t>(data));
}
} // namespace manotete::game::core
