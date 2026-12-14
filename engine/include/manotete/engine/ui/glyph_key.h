#ifndef MANOTETE_ENGINE_UI_GLYPH_KEY_H
#define MANOTETE_ENGINE_UI_GLYPH_KEY_H

#include <cstdint>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/** Packs a face and a code point into the key the glyph cache and the bake
    queue share, so a glyph queued once is never baked twice. */
std::uint64_t glyph_key(font_face face, std::uint32_t codepoint);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_GLYPH_KEY_H
