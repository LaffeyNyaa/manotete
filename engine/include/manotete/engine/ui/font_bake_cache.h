#ifndef MANO_ENGINE_UI_FONT_BAKE_CACHE_H
#define MANO_ENGINE_UI_FONT_BAKE_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/ui/font_set.h"
#include "manotete/engine/ui/text_rasterizer_types.h"

/// The whole life of one session's disk-backed glyph bake: which glyphs the
/// startup set needs, which are already known with their texels, and the one
/// background writer that saves what was newly baked when the set completes.
/// The handle is opaque and owned by the text engine state.
typedef struct mano_font_bake_cache mano_font_bake_cache_t;

/// Creates the cache a fresh session starts from, reading this fingerprint's
/// file when it is usable; empty but usable when no user data directory exists.
/// @param fonts The font set the bake fingerprint is computed from.
/// @return The cache, or NULL when it cannot be allocated.
mano_font_bake_cache_t *
mano_font_bake_cache_create(const mano_font_set_t *fonts);

/// Creates an empty cache with its background saver ready, for the store to
/// fill in.
/// @return The cache, or NULL when it cannot be allocated.
mano_font_bake_cache_t *mano_font_bake_cache_create_empty(void);

/// Waits for the background save and releases the cache; NULL is a no-op.
void mano_font_bake_cache_destroy(mano_font_bake_cache_t *cache);

/// @return The baked glyph table, texels included, applied from disk and filled
/// in by every fresh bake until the save.
mano_baked_glyph_table_t *
mano_font_bake_cache_entries(mano_font_bake_cache_t *cache);

/// @return True when the startup prebake asked for `key`.
bool mano_font_bake_cache_wants(const mano_font_bake_cache_t *cache,
                                uint64_t key);

/// Marks `key` as part of the startup set, so only those glyphs are saved; a
/// key already present is fine.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC when the set
/// cannot grow.
mano_status_t mano_font_bake_cache_mark_wanted(mano_font_bake_cache_t *cache,
                                               uint64_t key);

/// Drops the wanted key set, which the startup save releases.
void mano_font_bake_cache_clear_wanted(mano_font_bake_cache_t *cache);

/// Drops every entry in the glyph table, keeping its slot array.
void mano_font_bake_cache_clear_entries(mano_font_bake_cache_t *cache);

/// @return The cache directory, borrowed; may be empty.
const char *mano_font_bake_cache_directory(const mano_font_bake_cache_t *cache);

/// @return The cache file path, borrowed; may be empty.
const char *mano_font_bake_cache_path(const mano_font_bake_cache_t *cache);

/// @return The fingerprint naming this cache's file.
uint64_t
mano_font_bake_cache_fingerprint_value(const mano_font_bake_cache_t *cache);

/// @return True when a complete file for this fingerprint was parsed at
/// startup.
bool mano_font_bake_cache_disk_hit(const mano_font_bake_cache_t *cache);

/// @return True when the startup set was served entirely from disk.
bool mano_font_bake_cache_ready(const mano_font_bake_cache_t *cache);

/// Records whether the startup set came entirely from disk.
void mano_font_bake_cache_set_ready(mano_font_bake_cache_t *cache, bool value);

/// @return True when something was baked fresh this session.
bool mano_font_bake_cache_dirty(const mano_font_bake_cache_t *cache);

/// Records that a fresh bake needs to be saved.
void mano_font_bake_cache_set_dirty(mano_font_bake_cache_t *cache, bool value);

/// @return True when the startup set completed and the cache was frozen.
bool mano_font_bake_cache_finalized(const mano_font_bake_cache_t *cache);

/// Freezes the cache once the startup set completed.
void mano_font_bake_cache_set_finalized(mano_font_bake_cache_t *cache,
                                        bool value);

/// Saves the completed startup bake on one worker thread, moving the entries
/// out of `cache` into the job.
void mano_font_bake_cache_save(mano_font_bake_cache_t *cache);

/// Sets the directory and file path the store resolved for this fingerprint.
void mano_font_bake_cache_set_paths(mano_font_bake_cache_t *cache,
                                    const char *directory, const char *path);

/// Sets the fingerprint naming this cache's file.
void mano_font_bake_cache_set_fingerprint(mano_font_bake_cache_t *cache,
                                          uint64_t fingerprint);

/// Records whether a complete file for this fingerprint was parsed at startup.
void mano_font_bake_cache_set_disk_hit(mano_font_bake_cache_t *cache,
                                       bool value);

/// @return The background task set that owns the one save worker.
mano_background_task_set_t *
mano_font_bake_cache_saver(mano_font_bake_cache_t *cache);

#endif // MANO_ENGINE_UI_FONT_BAKE_CACHE_H
