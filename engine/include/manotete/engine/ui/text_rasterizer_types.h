#ifndef MANO_ENGINE_UI_TEXT_RASTERIZER_TYPES_H
#define MANO_ENGINE_UI_TEXT_RASTERIZER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/types.h"

/// One glyph rasterized at the bake size: its distance field texels plus its
/// metrics, all in em so any dp size can be laid out from them. `texels` is
/// `malloc`ed with `texel_size` bytes and owned by whoever holds the glyph.
typedef struct mano_baked_glyph {
    mano_font_face_t face;
    uint32_t codepoint;
    bool visible;
    float advance;
    float width;
    float height;
    float bearing_x;
    float bearing_y;
    int texel_width;
    int texel_height;
    uint8_t *texels;
    size_t texel_size;
} mano_baked_glyph_t;

/// What one slot of a baked-glyph table holds: nothing yet, a glyph, or the
/// tombstone an erased key leaves so a later probe of the same cluster still
/// reaches its own glyph.
typedef enum mano_baked_glyph_slot_state {
    MANO_BAKED_GLYPH_SLOT_EMPTY = 0,
    MANO_BAKED_GLYPH_SLOT_FILLED,
    MANO_BAKED_GLYPH_SLOT_TOMBSTONE
} mano_baked_glyph_slot_state_t;

/// One slot of a baked-glyph table: a packed face-and-code-point key and the
/// glyph it names.
typedef struct mano_baked_glyph_entry {
    uint64_t key;
    mano_baked_glyph_slot_state_t state;
    mano_baked_glyph_t glyph;
} mano_baked_glyph_entry_t;

/// Baked glyphs keyed like the atlas cache, texels included: applied from disk
/// at startup and filled in by every fresh bake until the save. `items` is
/// `malloc`ed with `capacity` slots and owned by the table; `count` counts the
/// filled ones.
typedef struct mano_baked_glyph_table {
    mano_baked_glyph_entry_t *items;
    size_t capacity;
    size_t count;
} mano_baked_glyph_table_t;

#endif // MANO_ENGINE_UI_TEXT_RASTERIZER_TYPES_H
