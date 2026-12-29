#ifndef MANO_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H
#define MANO_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_layout_types.h"

/// Rasterizes glyphs on the calling thread; owned by the text engine state.
typedef struct mano_text_rasterizer mano_text_rasterizer_t;

/// Packs glyph distance fields into pages; owned by the text engine state.
typedef struct mano_text_atlas mano_text_atlas_t;

/// Rasterizes queued glyphs on worker threads; owned by the text engine state.
typedef struct mano_text_prebaker mano_text_prebaker_t;

/// Disk-backed store of baked glyphs; owned by the text engine state.
typedef struct mano_font_bake_cache mano_font_bake_cache_t;

/// The live state of one text engine: the shared font blobs, the glyph cache
/// and atlas, the queued background bakes and the layout cache. A plain
/// aggregate the text engine owns and releases through its own functions.
typedef struct mano_text_engine_state {
    mano_font_set_t fonts;
    mano_text_rasterizer_t *rasterizer;
    mano_text_atlas_t *atlas;
    mano_text_prebaker_t *prebaker;
    mano_font_bake_cache_t *bake_cache;

    /// Cached glyphs with unique use ticks, so pruning the cache to a bounded
    /// hot set does not need a full sort on every frame.
    mano_glyph_cache_entry_t *glyphs;

    size_t glyph_count;
    size_t glyph_capacity;
    uint64_t glyph_clock;

    /// One stable slot per possible cached layout; a borrowed layout stays in
    /// its slot even after a later lookup evicts its cache entry.
    mano_layout_cache_entry_t **layouts;

    uint64_t layout_clock;

    uint32_t *prebake_codepoints;
    size_t prebake_codepoint_count;
    size_t prebake_total;
    size_t prebake_done;
    float scale;
    bool atlas_full;
} mano_text_engine_state_t;

#endif // MANO_ENGINE_UI_TEXT_ENGINE_STATE_TYPES_H
