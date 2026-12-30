#ifndef MANO_GAME_ASSETS_CACHE_H
#define MANO_GAME_ASSETS_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/gpu/renderer.h"

/// Decodes image files on worker threads and caches the uploaded textures.
/// The handle is opaque; the caller owns it and releases it with
/// `mano_asset_cache_destroy`.
typedef struct mano_asset_cache mano_asset_cache_t;

/// Creates a cache uploading through `gpu`, which must outlive the cache.
/// Relative paths are resolved against `root_dir`; absolute paths load as-is.
/// @param gpu Renderer used for texture uploads; must not be NULL.
/// @param root_dir Borrowed user data directory; NULL or empty leaves relative
/// paths unchanged.
/// @param root_dir_size Byte count of `root_dir`.
/// @return The new handle, or NULL when the worker pool or lock cannot start.
mano_asset_cache_t *mano_asset_cache_create(mano_renderer_t *gpu,
                                            const char *root_dir,
                                            size_t root_dir_size);

/// Drops every texture and job, joins the workers and releases the handle.
/// NULL is a no-op.
void mano_asset_cache_destroy(mano_asset_cache_t *cache);

/// Returns the texture uploaded for `path`, or `MANO_TEXTURE_NONE` until a
/// worker decode and the main-thread upload have finished. Unknown paths are
/// copied and queued for decoding.
/// @param path Borrowed path; empty returns `MANO_TEXTURE_NONE`.
mano_texture_id_t mano_asset_cache_texture(mano_asset_cache_t *cache,
                                           const char *path, size_t path_size);

/// Starts loading a path without waiting for the texture.
void mano_asset_cache_prefetch(mano_asset_cache_t *cache, const char *path,
                               size_t path_size);

/// Uploads finished decodes within a per-frame budget. Call once per frame.
void mano_asset_cache_pump(mano_asset_cache_t *cache);

/// @return Textures still being decoded or waiting for upload.
uint32_t mano_asset_cache_pending(const mano_asset_cache_t *cache);

/// @return True when `path` has an uploaded texture.
bool mano_asset_cache_loaded(const mano_asset_cache_t *cache, const char *path,
                             size_t path_size);

/// @return True once the asset is uploaded or has permanently failed; false
/// while it is queued, decoding or waiting for a retry.
bool mano_asset_cache_settled(const mano_asset_cache_t *cache, const char *path,
                              size_t path_size);

/// Marks the asset at `path` for reloading; the texture in view stays until
/// the new one is ready.
void mano_asset_cache_invalidate(mano_asset_cache_t *cache, const char *path,
                                 size_t path_size);

/// Destroys the texture at `path` and forgets the entry.
void mano_asset_cache_drop(mano_asset_cache_t *cache, const char *path,
                           size_t path_size);

/// Destroys every texture and drops every queued job.
void mano_asset_cache_clear(mano_asset_cache_t *cache);

#endif // MANO_GAME_ASSETS_CACHE_H
