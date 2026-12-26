#ifndef MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_INTERNAL_TYPES_H

#include <cstdint>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/ui/text_rasterizer.h"

namespace manotete::engine::ui {
/// The promise a bake file header carries: how many rows the body holds, how
/// large the body inflates to, and the compressed bytes themselves.
struct bake_header {
    std::uint32_t count = 0;
    std::uint32_t raw_size = 0;
    core::const_byte_span payload;
};

/// One decoded row: its map key and the glyph that key stands for. Bundled so
/// the two outputs of the row reader cannot be swapped at a call.
struct bake_row {
    std::uint64_t key = 0;
    baked_glyph glyph;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FONT_BAKE_CACHE_INTERNAL_TYPES_H
