#ifndef MANO_GAME_CORE_TEXT_LIST_H
#define MANO_GAME_CORE_TEXT_LIST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/core/text_list_types.h"

/// Initializes an empty list.
void mano_text_list_init(mano_text_list_t *list);

/// Releases every owned text and zeroes the list. NULL is a no-op.
void mano_text_list_destroy(mano_text_list_t *list);

/// Removes every item without releasing the block.
void mano_text_list_clear(mano_text_list_t *list);

/// Appends a copy of `size` bytes at `text`.
/// @return OK, ERR_INVALID for a NULL text with a non-zero size, or ERR_ALLOC.
mano_status_t mano_text_list_push(mano_text_list_t *list, const char *text,
                                  size_t size);

/// @return True when `list` contains a text equal to `size` bytes at `text`.
bool mano_text_list_contains(const mano_text_list_t *list, const char *text,
                             size_t size);

/// @return True when `list` contains any text other than `except`.
bool mano_text_list_has_other(const mano_text_list_t *list, const char *except,
                              size_t except_size);

/// Removes the item at `index`, preserving the order of the remaining items.
void mano_text_list_remove_at(mano_text_list_t *list, size_t index);

#endif // MANO_GAME_CORE_TEXT_LIST_H
