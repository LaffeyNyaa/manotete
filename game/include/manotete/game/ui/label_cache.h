#ifndef MANO_GAME_UI_LABEL_CACHE_H
#define MANO_GAME_UI_LABEL_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// Starts a key that folds everything a cached label depends on.
uint64_t mano_label_key_seed(void);

/// Folds one unsigned value into a running label key.
uint64_t mano_label_key_value(uint64_t key, uint64_t value);

/// Folds `size` bytes at `text` into a running label key.
uint64_t mano_label_key_text(uint64_t key, const char *text, size_t size);

/// One formatted label remembered between frames. The handle owns its text.
typedef struct mano_label_cache mano_label_cache_t;

/// @return An empty cache, or NULL on allocation failure.
mano_label_cache_t *mano_label_cache_create(void);

/// Releases `cache`; NULL is a no-op.
void mano_label_cache_destroy(mano_label_cache_t *cache);

/// @return True when the stored text was built for `key`.
bool mano_label_cache_matches(const mano_label_cache_t *cache, uint64_t key);

/// @return The borrowed NUL-terminated stored text, or NULL.
const char *mano_label_cache_text(const mano_label_cache_t *cache);

/// Replaces the stored text and records `key` it was built for.
/// @return OK, or ERR_ALLOC when the text cannot be copied.
mano_status_t mano_label_cache_store(mano_label_cache_t *cache, uint64_t key,
                                     const char *text, size_t size);

#endif // MANO_GAME_UI_LABEL_CACHE_H
