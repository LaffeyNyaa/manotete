#include "manotete/engine/ui/glyph_key.h"

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {

std::uint64_t glyph_key(font_face face, std::uint32_t codepoint) {
    return (static_cast<std::uint64_t>(static_cast<int>(face) & 0xFF) << 32) |
           static_cast<std::uint64_t>(codepoint);
}

} // namespace manotete::engine::ui
