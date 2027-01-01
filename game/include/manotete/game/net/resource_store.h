#ifndef MANO_GAME_NET_RESOURCE_STORE_H
#define MANO_GAME_NET_RESOURCE_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol_core_types.h"
#include "manotete/game/net/resource_store_types.h"

/// Client-side content-addressed cache of room resources, verifying cached
/// files by SHA-256 before they may count as available and storing received
/// chunks only when their finished bytes match the announced digest.
typedef struct mano_resource_store mano_resource_store_t;

/// Creates a store rooted at `user_dir`. `user_dir` is copied.
mano_resource_store_t *mano_resource_store_create(const char *user_dir,
                                                  size_t user_dir_size);

void mano_resource_store_destroy(mano_resource_store_t *store);

/// @return Index of the row, or -1 when the rel is unsafe, the digest invalid
/// or the store is full.
int mano_resource_store_add(mano_resource_store_t *store,
                            const uint8_t hash[MANO_HASH_SIZE], uint32_t size,
                            uint8_t kind, uint32_t owner, const char *rel,
                            size_t rel_size);

/// @return Index of the (owner, rel) row, or -1.
int mano_resource_store_find(const mano_resource_store_t *store, uint32_t owner,
                             const char *rel, size_t rel_size);

/// @return Index of the row carrying `hash`, or -1.
int mano_resource_store_find_hash(const mano_resource_store_t *store,
                                  const uint8_t hash[MANO_HASH_SIZE]);

/// @return Borrowed row at `index`, or NULL.
const mano_resource_entry_t *
mano_resource_store_at(const mano_resource_store_t *store, size_t index);

/// @return Mutable row at `index`, or NULL.
mano_resource_entry_t *mano_resource_store_at_mut(mano_resource_store_t *store,
                                                  size_t index);

/// @return All catalogued rows in insertion order.
const mano_resource_entry_list_t *
mano_resource_store_entries(const mano_resource_store_t *store);

/// @return malloc'ed cache file path for `hash` and `rel`; caller frees.
char *mano_resource_store_cache_file(const mano_resource_store_t *store,
                                     const uint8_t hash[MANO_HASH_SIZE],
                                     const char *rel, size_t rel_size);

/// Starts or checks a cache verification for `hash` and `rel`, promoting the
/// row to available once the cached file's SHA-256 matches `size` bytes.
/// @return OK when the cache already holds exactly this content.
mano_status_t mano_resource_store_cache_hit(mano_resource_store_t *store,
                                            const uint8_t hash[MANO_HASH_SIZE],
                                            const char *rel, size_t rel_size,
                                            uint32_t size);

/// Applies completed verifications; call once per frame before availability.
void mano_resource_store_pump(mano_resource_store_t *store);

/// Records a digest already verified elsewhere so it is not hashed again.
void mano_resource_store_note_verified(mano_resource_store_t *store,
                                       const uint8_t hash[MANO_HASH_SIZE],
                                       const char *rel, size_t rel_size,
                                       uint32_t size);

/// Verifies `bytes` against `hash` and writes them to the cache file.
/// @return malloc'ed stored path on match, or NULL.
char *mano_resource_store_store_verified(mano_resource_store_t *store,
                                         const uint8_t hash[MANO_HASH_SIZE],
                                         const char *rel, size_t rel_size,
                                         const uint8_t *bytes, size_t size);

/// @return OK while any cache verification is still running.
mano_status_t mano_resource_store_checking(const mano_resource_store_t *store);

/// @return True while this row's cache file is being verified.
bool mano_resource_store_cache_check_pending(const mano_resource_store_t *store,
                                             const uint8_t hash[MANO_HASH_SIZE],
                                             const char *rel, size_t rel_size);

bool mano_resource_store_downloading(const mano_resource_store_t *store,
                                     int index);

/// @return Index of the first row receiving chunks, or -1.
int mano_resource_store_first_downloading(const mano_resource_store_t *store);

/// Drops the partial download of `index` so a retry starts over.
void mano_resource_store_reset_download(mano_resource_store_t *store,
                                        int index);

void mano_resource_store_set_path(mano_resource_store_t *store, int index,
                                  const char *path, size_t path_size);

void mano_resource_store_remove_owner(mano_resource_store_t *store,
                                      uint32_t owner);

void mano_resource_store_clear(mano_resource_store_t *store);
void mano_resource_store_refresh(mano_resource_store_t *store);

/// @return Number of rows still missing; peers must report zero to enter.
uint32_t mano_resource_store_missing_count(const mano_resource_store_t *store);

uint64_t mano_resource_store_total_bytes(const mano_resource_store_t *store);

uint64_t
mano_resource_store_available_bytes(const mano_resource_store_t *store);

uint64_t mano_resource_store_received_bytes(const mano_resource_store_t *store);

/// Allocates the `.part` sibling for `index` and starts a chunked download.
mano_status_t mano_resource_store_begin_download(mano_resource_store_t *store,
                                                 int index,
                                                 uint32_t chunk_count,
                                                 uint32_t total_size);

/// Appends one chunk at its exact expected offset, finalizing the file on the
/// last chunk and setting `*out_completed` when finished.
mano_status_t
mano_resource_store_receive_chunk(mano_resource_store_t *store, int index,
                                  const mano_resource_chunk_header_t *chunk,
                                  uint32_t offset, const uint8_t *data,
                                  size_t size, bool *out_completed);

#endif // MANO_GAME_NET_RESOURCE_STORE_H
