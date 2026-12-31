#ifndef MANO_ENGINE_PLATFORM_CACHE_H
#define MANO_ENGINE_PLATFORM_CACHE_H

/// Removes everything inside the regenerable startup caches under the
/// preference directory and recreates them empty: `cache/shaders` and
/// `cache/fonts`. Other entries under `cache`, such as downloaded resources,
/// blobs and digests, stay untouched. Logs `logCacheCleared` once after
/// clearing; does nothing when no writable preference directory is available,
/// and never reports failures so a cache problem cannot block startup.
void mano_cache_clear(void);

#endif // MANO_ENGINE_PLATFORM_CACHE_H
