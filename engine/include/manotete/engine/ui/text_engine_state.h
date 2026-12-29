#ifndef MANO_ENGINE_UI_TEXT_ENGINE_STATE_H
#define MANO_ENGINE_UI_TEXT_ENGINE_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/text_engine_state_types.h"
#include "manotete/engine/ui/types.h"

/// How many finished glyphs one budgeted drain packs before checking the clock.
#define MANO_GLYPH_PACK_BATCH 32

/// Time budget for packing glyphs during a frame boundary.
#define MANO_GLYPH_PACK_BUDGET_MICROSECONDS 800ULL

/// Builds the state a text engine owns: it reads the shared font set once,
/// opens the atlas and starts the background glyph bakers.
/// @param target Renderer that owns every atlas page; borrowed for the state's
/// lifetime.
/// @param out Receives the state; released with
/// `mano_text_engine_state_release`.
/// @return OK, ERR_INVALID for a NULL argument, ERR_ALLOC, or ERR_STATE when
/// the font set or atlas cannot be created.
mano_status_t mano_text_engine_state_create(mano_renderer_t *target,
                                            mano_text_engine_state_t *out);

/// Releases every handle, glyph, layout and font blob the state owns.
void mano_text_engine_state_release(mano_text_engine_state_t *state);

/// Returns the baked glyph for `face` and `codepoint`, starting a background
/// bake and returning an invisible placeholder with the final advance on a
/// miss, so the layout never stalls the frame that first prints the glyph.
/// @return The cached glyph, borrowed until the state is released or pruned.
const mano_text_glyph_t *
mano_text_engine_state_bake_glyph(mano_text_engine_state_t *state,
                                  mano_font_face_t face, uint32_t codepoint);

/// Bakes one glyph synchronously, used for the startup loading screen text.
/// @return The cached glyph, borrowed until the state is released or pruned.
const mano_text_glyph_t *mano_text_engine_state_bake_glyph_now(
    mano_text_engine_state_t *state, mano_font_face_t face, uint32_t codepoint);

/// @return Glyph advance in dp for one code point at `size` dp.
float mano_text_engine_state_advance_of(mano_text_engine_state_t *state,
                                        mano_font_face_t face,
                                        uint32_t codepoint, float size);

/// @return Natural line height in dp for `face` at `size` dp.
float mano_text_engine_state_natural_line_height(
    const mano_text_engine_state_t *state, mano_font_face_t face, float size);

/// Packs finished background bakes within `budget_microseconds` and settles the
/// disk cache once the startup set completes.
void mano_text_engine_state_drain_glyphs(mano_text_engine_state_t *state,
                                         uint64_t budget_microseconds);

/// Queues the startup code points plus the interface's ASCII symbols for
/// background rasterization, applying any glyphs already held on disk.
/// @param codepoints Code points to bake; may be NULL when `count` is zero.
/// @param count Number of code points.
void mano_text_engine_state_queue_prebake(mano_text_engine_state_t *state,
                                          const uint32_t *codepoints,
                                          size_t count);

/// Reopens the atlas when it filled up, re-queuing the hottest visible glyphs
/// in the background rather than rebaking the whole startup set at once.
void mano_text_engine_state_rebuild_atlas(mano_text_engine_state_t *state);

/// The layout of one text run under one style and box width, built on first
/// use and cached for later frames.
/// @return The borrowed layout, valid until released with
/// `mano_text_engine_state_release_layout`.
const mano_text_layout_t *mano_text_engine_state_get_layout(
    mano_text_engine_state_t *state, const char *text, size_t size,
    const mano_text_style_t *style, float width, bool wrap, bool ellipsis);

/// Ends one caller's borrow of `layout`.
void mano_text_engine_state_release_layout(mano_text_engine_state_t *state,
                                           const mano_text_layout_t *layout);

/// Drops every cached layout, for example after a language change.
void mano_text_engine_state_clear_layouts(mano_text_engine_state_t *state);

#endif // MANO_ENGINE_UI_TEXT_ENGINE_STATE_H
