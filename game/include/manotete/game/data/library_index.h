#ifndef MANO_GAME_DATA_LIBRARY_INDEX_H
#define MANO_GAME_DATA_LIBRARY_INDEX_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/sha256_digest_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Indexes the content of this machine's own map and character libraries, so a
/// resource the room shares is served from a manual import instead of being
/// downloaded a second time. Files are keyed by digest, never by name.
typedef struct mano_library_index mano_library_index_t;

/// Creates an index for `user_dir`, which is borrowed for the index's lifetime.
/// @param user_dir Borrowed user directory path.
/// @param user_dir_size Byte count of `user_dir`.
/// @param out Receives the handle on success; caller releases with
/// `mano_library_index_destroy`.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_library_index_create(const char *user_dir,
                                        size_t user_dir_size,
                                        mano_library_index_t **out);

/// Stops the hashing worker and releases `index`; NULL is a no-op.
/// @param index Index to release.
void mano_library_index_destroy(mano_library_index_t *index);

/// Walks the two library folders on the calling thread and hashes the files on
/// a worker. Starting twice changes nothing.
/// @param index Index to start; must not be NULL.
void mano_library_index_start(mano_library_index_t *index);

/// Applies the hashes the worker finished; call once per frame.
/// @param index Index to pump; must not be NULL.
void mano_library_index_pump(mano_library_index_t *index);

/// @param index Index to read; must not be NULL.
/// @return True when every library file was hashed, so a miss is final.
bool mano_library_index_ready(const mano_library_index_t *index);

/// @param index Index to read; must not be NULL.
/// @param digest Content digest to look up.
/// @return OK and the first library path with that content, which the caller
/// frees; empty text when no file has it; ERR_INVALID or ERR_ALLOC.
mano_text_result_t mano_library_index_find(const mano_library_index_t *index,
                                           mano_sha256_digest_t digest);

#endif // MANO_GAME_DATA_LIBRARY_INDEX_H
