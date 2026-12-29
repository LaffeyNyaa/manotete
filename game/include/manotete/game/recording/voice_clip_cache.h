#ifndef MANO_GAME_RECORDING_VOICE_CLIP_CACHE_H
#define MANO_GAME_RECORDING_VOICE_CLIP_CACHE_H

#include <stddef.h>

#include "manotete/engine/media/clip.h"

/// Decoded voice clips by file path, bounded so a replay never holds every
/// utterance of a long recording in memory. The handle is opaque and owns the
/// cached clips; borrowed clip pointers stay valid until the cache is mutated
/// or destroyed.
typedef struct mano_voice_clip_cache mano_voice_clip_cache_t;

/// Creates an empty bounded cache.
/// @return New handle, or NULL when memory runs out; release with
/// `mano_voice_clip_cache_destroy`.
mano_voice_clip_cache_t *mano_voice_clip_cache_create(void);

/// Releases the cache and every clip it owns; NULL is a no-op.
void mano_voice_clip_cache_destroy(mano_voice_clip_cache_t *cache);

/// Finds a cached clip by path.
/// @param path Borrowed path key.
/// @param path_size Byte count of `path`.
/// @return Borrowed clip, or NULL when absent.
const mano_clip_t *mano_voice_clip_cache_find(mano_voice_clip_cache_t *cache,
                                              const char *path,
                                              size_t path_size);

/// Inserts a clip under `path`, taking ownership of `clip`. Replacing an
/// existing entry or evicting the oldest entry destroys the displaced clip.
/// @param clip Owned clip; NULL removes the entry without inserting anything.
void mano_voice_clip_cache_insert(mano_voice_clip_cache_t *cache,
                                  const char *path, size_t path_size,
                                  mano_clip_t *clip);

#endif // MANO_GAME_RECORDING_VOICE_CLIP_CACHE_H
