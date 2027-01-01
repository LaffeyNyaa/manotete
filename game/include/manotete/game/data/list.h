#ifndef MANO_GAME_DATA_LIST_H
#define MANO_GAME_DATA_LIST_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Growth and removal steps shared by the model's per-element-type lists, each
/// a plain `{ items, count, capacity }` struct. The helpers own no type of
/// their own; they only move bytes so a model file keeps one copy of the
/// bookkeeping per list.

/// Grows the block at `items` so `needed` entries of `element_size` bytes fit,
/// keeping the entries already stored.
/// @param items Borrowed address of the `malloc`ed block; replaced on growth.
/// @param capacity Borrowed entry capacity of the block.
/// @param needed Entry count that must fit.
/// @param element_size Byte size of one entry.
/// @return OK, ERR_INVALID for a NULL address, or ERR_ALLOC, which leaves the
/// block untouched.
mano_status_t mano_list_reserve(void **items, size_t *capacity, size_t needed,
                                size_t element_size);

/// Drops the entry at `index` of a list by shifting the entries after it down
/// by one. The caller releases what the entry owned first and checks
/// `index < *count`.
/// @param items Block of entries.
/// @param count Borrowed entry count of the list.
/// @param index Position to drop.
/// @param element_size Byte size of one entry.
void mano_list_remove_at(const void *items, size_t *count, size_t index,
                         size_t element_size);

#endif // MANO_GAME_DATA_LIST_H
