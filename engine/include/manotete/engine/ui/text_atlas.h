#ifndef MANO_ENGINE_UI_TEXT_ATLAS_H
#define MANO_ENGINE_UI_TEXT_ATLAS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/text_atlas_types.h"

/// Side length in texels of every page.
#define MANO_TEXT_ATLAS_PAGE_SIZE 2048

/// Packs glyph distance fields into square pages of one single-channel texture,
/// so a single glyph serves every dp size the interface draws. The handle is
/// opaque and borrows the renderer it was created with.
typedef struct mano_text_atlas mano_text_atlas_t;

/// Creates an atlas and opens its first page.
/// @param gpu Renderer that owns every page texture; borrowed for the handle's
/// lifetime.
/// @param out Receives the handle only on success.
/// @return OK, ERR_INVALID for a NULL argument, ERR_ALLOC, or ERR_STATE when
/// the first page texture cannot be created.
mano_status_t mano_text_atlas_create(mano_renderer_t *gpu,
                                     mano_text_atlas_t **out);

/// Destroys every page texture and releases the handle; NULL is a no-op.
void mano_text_atlas_destroy(mano_text_atlas_t *atlas);

/// @param extent Glyph extent to test.
/// @return False for an extent that can never fit on a page; never retry one.
bool mano_text_atlas_holds(mano_texel_extent_t extent);

/// Reserves room for a glyph of this extent, opening a new page when the
/// current ones are full.
/// @return OK, ERR_INVALID for a NULL argument or an extent that can never fit
/// a page, or ERR_STATE when the atlas is full.
mano_status_t mano_text_atlas_reserve(mano_text_atlas_t *atlas,
                                      mano_texel_extent_t extent,
                                      mano_atlas_slot_t *slot);

/// Uploads the glyph texels into the reserved slot; an out-of-range page or
/// empty texels are ignored.
void mano_text_atlas_upload(mano_text_atlas_t *atlas, mano_atlas_slot_t slot,
                            mano_texel_extent_t extent, const uint8_t *texels,
                            size_t texels_size);

/// @return The page texture, or `MANO_TEXTURE_NONE` for a page
/// the atlas does not hold.
mano_texture_id_t mano_text_atlas_texture(const mano_text_atlas_t *atlas,
                                          int page);

/// @return Number of open pages; zero when reset could not reopen one.
int mano_text_atlas_page_count(const mano_text_atlas_t *atlas);

/// Drops every page and starts over on an empty one, so the atlas can be
/// refilled once it ran out of room. Only safe at a frame boundary, where no
/// recorded geometry still refers to the old pages.
void mano_text_atlas_reset(mano_text_atlas_t *atlas);

#endif // MANO_ENGINE_UI_TEXT_ATLAS_H
