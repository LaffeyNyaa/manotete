#ifndef MANO_ENGINE_UI_FONT_BAKE_STORE_H
#define MANO_ENGINE_UI_FONT_BAKE_STORE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/font_bake_cache.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer_types.h"

/// @param fingerprint The value naming this bake's cache file.
/// @return OK and the owned file name, which the caller frees.
mano_text_result_t mano_font_bake_store_file_name(uint64_t fingerprint);

/// @param path A cache file's path, relative or absolute.
/// @return The name without its directory part, borrowed from `path`, so it
/// matches a listing entry on either separator.
const char *mano_font_bake_store_file_tail(const char *path);

/// Reads this fingerprint's cache file, discarding a file that cannot serve
/// the bake so the completed bake rewrites it cleanly.
/// @param path The cache file to read; empty or NULL when no user data
/// directory exists.
/// @param fingerprint The value the file's header must carry.
/// @param out Receives the stored glyphs; released with
/// `mano_baked_glyph_table_release`. Left untouched on failure.
/// @return OK, ERR_INVALID, ERR_PARSE, ERR_ALLOC or ERR_IO.
mano_status_t mano_font_bake_store_read_entries(const char *path,
                                                uint64_t fingerprint,
                                                mano_baked_glyph_table_t *out);

/// Keeps this fingerprint's file plus the most recently touched few, so an
/// update loop does not leave a stale file for every version forever.
/// @param directory Directory to clean.
/// @param keep The file this session's save just wrote; never removed.
void mano_font_bake_store_prune(const char *directory, const char *keep);

/// Saves the completed startup bake on one worker thread: a startup bake file
/// is tens of megabytes raw, too much to write on the frame the menu fades in.
void mano_font_bake_store_save(mano_font_bake_cache_t *cache);

/// Builds the cache a fresh session starts from.
/// @param fonts The font set the bake fingerprint is computed from.
/// @return The cache, or NULL when it cannot be allocated.
mano_font_bake_cache_t *
mano_font_bake_store_create_cache(const mano_font_set_t *fonts);

#endif // MANO_ENGINE_UI_FONT_BAKE_STORE_H
