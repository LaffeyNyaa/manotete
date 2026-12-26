#ifndef MANOTETE_ENGINE_UI_TEXT_ATLAS_TYPES_H
#define MANOTETE_ENGINE_UI_TEXT_ATLAS_TYPES_H

namespace manotete::engine::ui {
/// One glyph inside the distance-field atlas with its metrics in em.
struct text_glyph {
    int page = -1;
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 0.0F;
    float v1 = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    float bearing_x = 0.0F;
    float bearing_y = 0.0F;
    float advance = 0.0F;
    bool visible = false;
};

/// Where a reserved glyph landed on an atlas page; packed so a caller cannot
/// mix the three plain integers up.
struct atlas_slot {
    int page = -1;
    int x = 0;
    int y = 0;
};

/// The size of one glyph image in texels; packed so a width can never land in
/// the height slot.
struct texel_extent {
    int width = 0;
    int height = 0;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TEXT_ATLAS_TYPES_H
