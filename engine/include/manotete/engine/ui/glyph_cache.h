#ifndef MANO_ENGINE_UI_GLYPH_CACHE_H
#define MANO_ENGINE_UI_GLYPH_CACHE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/text_engine_state_types.h"
#include "manotete/engine/ui/text_rasterizer_types.h"

/// Records this use of one glyph; the stamps are unique ticks, so the coldest
/// entries of the cache can be picked without a full sort.
void mano_glyph_cache_stamp(mano_text_engine_state_t *state, uint64_t key);

/// Once the startup set has settled, the cache may not outgrow its budget: an
/// evicted glyph re-bakes on demand like any cold one.
void mano_glyph_cache_prune(mano_text_engine_state_t *state);

/// Stores one finished glyph: a placeholder already in the table is overwritten
/// in place, every other glyph is inserted and the cache pruned to its budget.
/// @return The glyph now held by the cache, or NULL when it could not be
/// inserted.
mano_text_glyph_t *mano_glyph_cache_finish(mano_text_engine_state_t *state,
                                           uint64_t key,
                                           const mano_text_glyph_t *glyph,
                                           bool placeholder);

/// @param out Receives the `malloc`ed array of keys, hottest first; the caller
/// frees it.
/// @param count Receives the number of keys in `out`.
/// @return OK or ERR_ALLOC.
mano_status_t mano_glyph_cache_hottest(const mano_text_engine_state_t *state,
                                       uint64_t **out, size_t *count);

/// Ends the cache's life with the startup set: once every queued glyph has
/// reached the atlas the file is written from the worker thread and the texel
/// copy held for the save goes away.
void mano_glyph_cache_settle(mano_text_engine_state_t *state);

/// Stores one finished bake in the glyph cache and in the atlas, keeping its
/// texels for the disk save when the key belongs to the startup set. `steal`
/// lets the save take the texels by move rather than copying them.
/// @return The glyph now held by the cache, or NULL when it could not be
/// inserted.
mano_text_glyph_t *mano_glyph_cache_store_baked(mano_text_engine_state_t *state,
                                                const mano_baked_glyph_t *baked,
                                                bool steal);

#endif // MANO_ENGINE_UI_GLYPH_CACHE_H
