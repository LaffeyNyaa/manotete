#ifndef MANO_ENGINE_GPU_GL_PROGRAM_CACHE_H
#define MANO_ENGINE_GPU_GL_PROGRAM_CACHE_H

#if !defined(_WIN32)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/gl_api_types.h"

#define MANO_GL_PROGRAM_CACHE_FORMAT "manoteteglsl2"

#define MANO_GL_PROGRAM_CACHE_META_NAME "program.meta"

#define MANO_GL_PROGRAM_CACHE_BINARY_NAME "program.bin"

/// Result of loading the cached program: on OK `program` is a linked GL
/// program handle. The cache is keyed on the shader sources and the GL
/// strings, so a driver or shader change invalidates it.
typedef struct mano_gl_program_cache_load_result {
    mano_status_t status;
    uint32_t program;
} mano_gl_program_cache_load_result_t;

/// The on-disk cache of the linked UI program: a driver program binary plus the
/// identity it was built for, so a relaunch skips shader compilation. The
/// handle is opaque; an empty directory disables the cache.
typedef struct mano_gl_program_cache mano_gl_program_cache_t;

/// Identity the cache is keyed on: the FNV-1a chain of the cache format marker,
/// the vertex and fragment sources, GL_VERSION and GL_RENDERER. Exposed so a
/// test can check that a changed driver string or shader invalidates the key.
/// @param api Entry points of the current context; NULL hashes empty GL
/// strings instead of failing.
/// @param vertex_source Vertex shader source text; borrowed for the call.
/// @param vertex_source_size Size of `vertex_source` in bytes.
/// @param fragment_source Fragment shader source text; borrowed for the call.
/// @param fragment_source_size Size of `fragment_source` in bytes.
/// @return The 64-bit fingerprint written into `program.meta`.
uint64_t mano_gl_program_cache_fingerprint(const mano_gl_api_t *api,
                                           const char *vertex_source,
                                           size_t vertex_source_size,
                                           const char *fragment_source,
                                           size_t fragment_source_size);

/// Parses the text `program.meta` of the cache.
/// @param meta Text of the meta file; borrowed for the call.
/// @param meta_size Size of `meta` in bytes.
/// @param identity Fingerprint the entry must match.
/// @param format Receives the driver binary format; only written on success.
/// @param length Receives the binary byte length; only written on success.
/// @return True when the meta names this identity and a positive length.
bool mano_gl_program_cache_parse_meta(const char *meta, size_t meta_size,
                                      uint64_t identity, uint32_t *format,
                                      int *length);

/// Creates the cache kept under `directory`; an empty directory disables it.
/// @param directory Borrowed directory path, copied before the call returns.
/// @param directory_size Size of `directory` in bytes.
/// @return The new handle, or NULL when it cannot be allocated.
mano_gl_program_cache_t *mano_gl_program_cache_create(const char *directory,
                                                      size_t directory_size);

/// Releases the cache handle; NULL is a no-op.
void mano_gl_program_cache_destroy(mano_gl_program_cache_t *cache);

/// Loads the cached program and links it from the driver binary.
/// @param cache Cache handle.
/// @param api Entry points of the current context.
/// @return OK with `program` set to the linked handle, ERR_STATE when no
/// usable entry exists (missing files, a stale fingerprint, a length mismatch
/// or a rejected binary), ERR_NOT_FOUND when the cache is disabled, or
/// ERR_ALLOC.
mano_gl_program_cache_load_result_t
mano_gl_program_cache_load(mano_gl_program_cache_t *cache,
                           const mano_gl_api_t *api);

/// Stores `program`'s binary when the driver exports one; a disabled cache, a
/// zero program, a driver without program binaries, an empty export or a
/// failed file write is a no-op.
/// @param cache Cache handle.
/// @param api Entry points of the current context.
/// @param program GL program handle to export.
void mano_gl_program_cache_store(mano_gl_program_cache_t *cache,
                                 const mano_gl_api_t *api, uint32_t program);

#endif // defined(!_WIN32)

#endif // MANO_ENGINE_GPU_GL_PROGRAM_CACHE_H
