#pragma once

#include <cstdint>

#include "mano/engine/ui/types.h"

namespace mano::engine::ui {

/** Packs a face and a code point into the key the glyph cache and the bake
    queue share, so a glyph queued once is never baked twice. */
inline std::uint64_t glyph_key(font_face face, std::uint32_t codepoint) {
    return (static_cast<std::uint64_t>(static_cast<int>(face) & 0xFF) << 32) |
           static_cast<std::uint64_t>(codepoint);
}

} // namespace mano::engine::ui
