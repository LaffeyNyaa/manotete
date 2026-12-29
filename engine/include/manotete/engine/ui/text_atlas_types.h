#ifndef MANO_ENGINE_UI_TEXT_ATLAS_TYPES_H
#define MANO_ENGINE_UI_TEXT_ATLAS_TYPES_H

#include <stdbool.h>

/// One glyph inside the distance-field atlas with its metrics in em.
typedef struct mano_text_glyph {
    int page;
    float u0;
    float v0;
    float u1;
    float v1;
    float width;
    float height;
    float bearing_x;
    float bearing_y;
    float advance;
    bool visible;
} mano_text_glyph_t;

/// Where a reserved glyph landed on an atlas page; packed so a caller cannot
/// mix the three plain integers up.
typedef struct mano_atlas_slot {
    int page;
    int x;
    int y;
} mano_atlas_slot_t;

/// The size of one glyph image in texels; packed so a width can never land in
/// the height slot.
typedef struct mano_texel_extent {
    int width;
    int height;
} mano_texel_extent_t;

#endif // MANO_ENGINE_UI_TEXT_ATLAS_TYPES_H
