#ifndef MANO_ENGINE_UI_TEXT_RASTERIZER_H
#define MANO_ENGINE_UI_TEXT_RASTERIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer_types.h"
#include "manotete/engine/ui/types.h"

/// Pixels one em covers when a glyph is baked; every rasterizer and the disk
/// cache of baked glyphs share this one decision.
#define MANO_BAKE_PIXELS_PER_EM 48

/// Distance-field texels carried on each side of a glyph bitmap; the atlas pads
/// its slots by the same amount.
#define MANO_SPREAD_TEXELS 6

/// Rasterizes glyphs into distance fields on the calling thread. The handle is
/// opaque; the font files it reads are borrowed from the set it was created
/// with and must outlive it, so several rasterizers on several threads cost one
/// copy of each face instead of one per instance.
typedef struct mano_text_rasterizer mano_text_rasterizer_t;

/// Creates a rasterizer over `fonts`, opening one FreeType face per distinct
/// font file.
/// @param fonts The font set to open; borrowed for the handle's lifetime.
/// @param out Receives the handle only on success.
/// @return OK, ERR_INVALID for a NULL argument or a set with no usable body
/// face, ERR_STATE when FreeType cannot initialize, or ERR_ALLOC.
mano_status_t mano_text_rasterizer_create(const mano_font_set_t *fonts,
                                          mano_text_rasterizer_t **out);

/// Closes every face, tears FreeType down and releases the handle; NULL is a
/// no-op.
void mano_text_rasterizer_destroy(mano_text_rasterizer_t *rasterizer);

/// @return Ascent above the baseline, in em.
float mano_text_rasterizer_ascent_em(const mano_text_rasterizer_t *rasterizer,
                                     mano_font_face_t face);

/// @return Descent below the baseline, in em.
float mano_text_rasterizer_descent_em(const mano_text_rasterizer_t *rasterizer,
                                      mano_font_face_t face);

/// The face whose glyphs a role actually draws: when the device has no
/// distinct title font, both roles resolve to the body face and share one set
/// of baked glyphs and atlas texels instead of two.
/// @return The canonical role for `face`.
mano_font_face_t
mano_text_rasterizer_canonical_face(const mano_text_rasterizer_t *rasterizer,
                                    mano_font_face_t face);

/// Rasterizes one glyph, falling back to the fallback face and then to a
/// question mark the requested face cannot show.
/// @param out Receives the baked glyph; its texels are `malloc`ed and owned by
/// the caller, who releases the whole glyph with
/// `mano_baked_glyph_release`. A visible glyph has texels, an
/// invisible one only carries its advance.
/// @return True when a glyph could be produced at all; false when not even the
/// question mark exists.
bool mano_text_rasterizer_bake(mano_text_rasterizer_t *rasterizer,
                               mano_font_face_t face, uint32_t codepoint,
                               mano_baked_glyph_t *out);

/// @return Glyph advance in em, measured without rasterizing.
float mano_text_rasterizer_advance_em(mano_text_rasterizer_t *rasterizer,
                                      mano_font_face_t face,
                                      uint32_t codepoint);

/// Zeroes a baked glyph so a stack-allocated one can be passed straight in.
void mano_baked_glyph_init(mano_baked_glyph_t *glyph);

/// Releases the texels of `glyph` and zeroes it; NULL is a no-op.
void mano_baked_glyph_release(mano_baked_glyph_t *glyph);

/// Copies `source` into `destination`, texels included; `destination` is
/// released first so it never leaks what it held.
/// @return OK, ERR_ALLOC when the texels cannot be copied, or ERR_INVALID for
/// a NULL argument.
mano_status_t mano_baked_glyph_copy(const mano_baked_glyph_t *source,
                                    mano_baked_glyph_t *destination);

/// Moves `source` into `destination` and zeroes `source`, so the texels are
/// never copied.
void mano_baked_glyph_move(mano_baked_glyph_t *source,
                           mano_baked_glyph_t *destination);

/// Zeroes an empty table.
void mano_baked_glyph_table_init(mano_baked_glyph_table_t *table);

/// Releases every glyph and the slot array, then zeroes the table; NULL is a
/// no-op.
void mano_baked_glyph_table_release(mano_baked_glyph_table_t *table);

/// Drops every glyph but keeps the slot array, which a cache reuses between
/// sessions.
void mano_baked_glyph_table_clear(mano_baked_glyph_table_t *table);

/// @return The glyph stored under `key`, or NULL when the table holds none.
mano_baked_glyph_t *mano_baked_glyph_table_find(mano_baked_glyph_table_t *table,
                                                uint64_t key);

/// @return The stored glyph for `key`, inserted zeroed when absent; NULL when
/// the table cannot grow. `inserted`, when not NULL, receives true for a key
/// the table did not hold before.
mano_baked_glyph_t *
mano_baked_glyph_table_claim(mano_baked_glyph_table_t *table, uint64_t key,
                             bool *inserted);

/// Drops the glyph stored under `key`; a missing key is a no-op.
void mano_baked_glyph_table_erase(mano_baked_glyph_table_t *table,
                                  uint64_t key);

/// @return The slot at `index`, or NULL when the array does not reach it; a
/// slot whose state is not `FILLED` holds no glyph and its other fields are
/// meaningless.
const mano_baked_glyph_entry_t *
mano_baked_glyph_table_at(const mano_baked_glyph_table_t *table, size_t index);

/// @return The number of slots the table currently allocates, which is what
/// iteration bounds itself by.
size_t mano_baked_glyph_table_capacity(const mano_baked_glyph_table_t *table);

#endif // MANO_ENGINE_UI_TEXT_RASTERIZER_H
