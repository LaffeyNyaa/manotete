#include "manotete/engine/ui/glyph_key.h"

#include <stdint.h>

uint64_t mano_glyph_key(mano_font_face_t face, uint32_t codepoint) {
    return (((uint64_t)face & 0xFFU) << 32U) | (uint64_t)codepoint;
}
