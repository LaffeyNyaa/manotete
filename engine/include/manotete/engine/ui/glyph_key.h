#ifndef MANO_ENGINE_UI_GLYPH_KEY_H
#define MANO_ENGINE_UI_GLYPH_KEY_H

#include <stdint.h>

#include "manotete/engine/ui/types.h"

/// Packs a face and a code point into the key the glyph cache and the bake
/// queue share, so a glyph queued once is never baked twice.
/// @param face Role the glyph is baked for.
/// @param codepoint Code point the glyph draws.
/// @return The key naming that face and code point.
uint64_t mano_glyph_key(mano_font_face_t face, uint32_t codepoint);

#endif // MANO_ENGINE_UI_GLYPH_KEY_H
