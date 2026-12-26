#ifndef MANOTETE_ENGINE_UI_TEXT_RASTERIZER_TYPES_H
#define MANOTETE_ENGINE_UI_TEXT_RASTERIZER_TYPES_H

#include <cstdint>
#include <vector>

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
/// One glyph rasterized at the bake size: its distance field texels plus its
/// metrics, all in em so any dp size can be laid out from them.
struct baked_glyph {
    font_face face = font_face::Body;
    std::uint32_t codepoint = 0;
    bool visible = false;
    float advance = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    float bearing_x = 0.0F;
    float bearing_y = 0.0F;
    int texel_width = 0;
    int texel_height = 0;
    std::vector<std::uint8_t> texels;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_RASTERIZER_TYPES_H
